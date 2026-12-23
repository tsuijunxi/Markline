//
//  markline.cpp
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "markline.h"
#include "PortablePlatform.h"
#include "PortablePaintList.h"
#include "PortableRenderAccess.h"
#include "BlockContainerMountSpec.h"
#include "RenderDocument.h"
#include "RenderDocumentBuilder.h"
#include "StreamRenderSession.h"
#include "StreamDocumentBuildContext.h"
#include "ResourceSizeRegistry.h"
#include "MLLayoutConfig.h"
#include "PortableCustomContainer.h"
#include "PortableCustomMeasure.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <stdexcept>
#include <utility>
#include <vector>

struct MarklineEngine {
    std::shared_ptr<const md::PortableFontCollection> fonts;
};
struct MarklineDocument {
    struct ContainerSnapshot {
        MarklineContainerView geometry{};
        std::string tag, key, region;
    };
    struct CustomViewSnapshot {
        MarklineCustomViewView geometry{};
        std::string identifier, tag, key, block;
        std::map<std::string, std::string> attributes;
        std::vector<MarklineAttributeView> attributeViews;
    };
    std::vector<CustomViewSnapshot> customViewSnapshots;
    md::PortableCustomViewDefinitions customViews;
    std::vector<ContainerSnapshot> containerSnapshots;
    md::PortableContainerDefinitions containers;
    std::atomic<size_t> references{1};
    mutable std::once_flag accessibilityOnce;
    mutable md::AccessibilitySnapshot accessibility;
    mutable std::once_flag headingsOnce;
    mutable std::vector<md::DocumentHeading> headings;
    mutable std::once_flag imagesOnce;
    mutable std::shared_ptr<const md::RenderTree> imageTree;
    mutable std::vector<size_t> imageIndices;
    std::shared_ptr<md::RenderDocument> document;
    std::shared_ptr<const md::PortableFontCollection> fonts;
    std::shared_ptr<const md::MLBuildParam> parameters;
    std::shared_ptr<const md::MarkdownLayoutStyle> style;
    uint64_t resourceGeneration = 0;
    MarklineDocument(std::shared_ptr<md::RenderDocument> document, std::shared_ptr<const md::PortableFontCollection> fonts,
        std::shared_ptr<const md::MLBuildParam> parameters, uint64_t resourceGeneration,
        md::PortableContainerDefinitions definitions, md::PortableCustomViewDefinitions views = {})
        : customViews(std::move(views)), containers(std::move(definitions)), document(std::move(document)), fonts(std::move(fonts)),
          parameters(std::move(parameters)), resourceGeneration(resourceGeneration) {
        // Reused syntax nodes may share their deferred chrome with later builds.
        // Capture geometry now, before another layout can update that chrome.
        if ((!containers || containers->empty()) && (!customViews || customViews->empty())) return;
        const auto tree = this->document->getRenderTree();
        if (!tree) return;
        for (const auto& item : tree->renderSnapshot()->fragments()) {
            if (const auto view = std::dynamic_pointer_cast<md::PortableCustomView>(item.platformView)) {
                CustomViewSnapshot snapshot;
                const auto& r = item.rect;
                snapshot.geometry.x=r.x; snapshot.geometry.y=r.y; snapshot.geometry.width=r.width;
                snapshot.geometry.height=r.height; snapshot.geometry.baseline=item.baseline;
                snapshot.geometry.source_start=item.sourceRange.start; snapshot.geometry.source_end=item.sourceRange.end;
                snapshot.identifier=item.stableNodeId; snapshot.tag=view->tag; snapshot.key=view->key;
                snapshot.block=item.blockContainerId; snapshot.attributes=view->attributes;
                customViewSnapshots.push_back(std::move(snapshot));
                continue;
            }
            if (!item.isContainerChrome) continue;
            const auto chrome = std::dynamic_pointer_cast<md::PortableContainerChrome>(item.platformView);
            if (!chrome) continue;
            const auto& r = item.rect;
            const auto& b = chrome->body;
            ContainerSnapshot snapshot;
            snapshot.geometry = {r.x, r.y, r.width, r.height, b.x, b.y, b.width, b.height,
                nullptr, 0, nullptr, 0, nullptr, 0, item.sourceRange.start, item.sourceRange.end};
            snapshot.tag = chrome->tag;
            snapshot.key = chrome->key;
            snapshot.region = chrome->region;
            containerSnapshots.push_back(std::move(snapshot));
        }
        for (auto& snapshot : customViewSnapshots) for (const auto& attribute : snapshot.attributes)
            snapshot.attributeViews.push_back({attribute.first.c_str(),attribute.first.size(),attribute.second.c_str(),attribute.second.size()});
    }
};
struct MarklinePlaybackFrame {
    MarklinePlaybackFrameView view{};
    std::vector<MarklineRect> clips, chrome;
    std::string activeBlock, text;
};
struct MarklineActivation {
    std::shared_ptr<const md::ActivateEvent> event;
    std::vector<int32_t> path;
};
struct MarklineSelection { md::SelectionSnapshot snapshot; };
struct MarklineSearchResults { std::vector<md::SelectionSnapshot> matches; };
struct MarklinePaintList {
    std::atomic<size_t> references{1};
    std::unique_ptr<md::PortablePaintList> list;
};
struct MarklineStream {
    md::PortableContainerDefinitions containers;
    md::PortableCustomViewDefinitions customViews;
    std::shared_ptr<const md::MarkdownLayoutStyle> style;
    std::mutex mutex;
    std::mutex inputMutex;
    std::shared_ptr<const md::PortableFontCollection> fonts;
    std::shared_ptr<const md::MLBuildParam> parameters;
    md::StreamRenderSession session;
    std::unique_ptr<md::StreamDocumentBuildContext> context;
};

namespace md {
PortableRenderPublication portableRenderPublication(const MarklineDocument* document,
    int32_t blockIndex, bool pinned, int32_t layer) {
    if (!document || blockIndex < -1 || (blockIndex == -1 && (pinned || layer)) || layer < 0 || layer > 2)
        throw std::invalid_argument("Invalid native render publication");
    auto plan = blockIndex == -1 ? document->document->getMainRenderPlan() :
        document->document->getBlockContainerRenderPlan(static_cast<size_t>(blockIndex), pinned);
    if (!plan) throw std::invalid_argument("Missing native render plan");
    if (layer != 0) plan = std::make_shared<const RenderPlan>(
        BlockContainerPlanner::playbackLayer(*plan, static_cast<BlockPaintLayer>(layer)));
    return {std::move(plan), document->fonts};
}
}

namespace {
template<class Function> MarklineStatus protect(Function&& function) noexcept {
    try { return function(); }
    catch (const std::bad_alloc&) { return MARKLINE_OUT_OF_MEMORY; }
    catch (...) { return MARKLINE_INTERNAL_ERROR; }
}
const md::AccessibilitySnapshot& accessibilityFor(const MarklineDocument& document) {
    std::call_once(document.accessibilityOnce, [&] {
        document.accessibility = document.document->getAccessibilitySnapshot();
    });
    return document.accessibility;
}
const std::vector<md::DocumentHeading>& headingsFor(const MarklineDocument& document) {
    std::call_once(document.headingsOnce, [&] { document.headings = document.document->getHeadings(); });
    return document.headings;
}
void prepareImages(const MarklineDocument& document) {
    std::call_once(document.imagesOnce, [&] {
        const auto tree = document.document->getRenderTree();
        std::vector<size_t> indices;
        if (tree) {
            const auto& items = tree->queryIndex();
            for (size_t i = 0; i < items.size(); ++i) {
                const auto& item = items[i];
                if (item.type == md::FrameTypeCustomView && (!item.imageResourceId.empty() ||
                    (item.role == md::HitRegionRoleImage && !item.url.empty()))) indices.push_back(i);
            }
        }
        document.imageTree = tree;
        document.imageIndices = std::move(indices);
    });
}
const md::FrameRenderItem* imageFor(const MarklineDocument& document, size_t index) {
    prepareImages(document);
    return index < document.imageIndices.size() ? &document.imageTree->queryIndex()[document.imageIndices[index]] : nullptr;
}
const std::string& imageUrl(const md::FrameRenderItem& image) {
    return image.imageResourceId.empty() ? image.url : image.imageResourceId;
}
bool validCustomTag(const char* tag) {
    if (!tag || *tag<'a' || *tag>'z') return false;
    for (const char* c=tag;*c;++c) if (!((*c>='a'&&*c<='z')||(*c>='0'&&*c<='9')||*c=='-')) return false;
    return true;
}
bool validCustomViews(const MarklineCustomViewDefinition* views, size_t count) {
    if ((!views && count) || count>1024) return false;
    for (size_t i=0;i<count;++i) {
        const auto& v=views[i];
        if (!validCustomTag(v.tag)) return false;
        for (double value : {v.width,v.height,v.depth}) if (!std::isfinite(value)||value<0||value>32768) return false;
        if (!v.measure && (v.width<=0 || v.height+v.depth<=0 || v.height+v.depth>32768)) return false;
        for (size_t j=0;j<i;++j) if (std::strcmp(v.tag,views[j].tag)==0 && std::strcmp(v.key ? v.key : "",views[j].key ? views[j].key : "")==0) return false;
    }
    return true;
}
md::PortableCustomViewDefinitions copyCustomViews(const MarklineOptions& options) {
    if (!options.custom_view_count) return {};
    auto result=std::make_shared<std::vector<md::PortableCustomViewDefinition>>();
    result->reserve(options.custom_view_count);
    for (size_t i=0;i<options.custom_view_count;++i) {
        const auto& v=options.custom_views[i]; result->push_back({v.tag,v.key ? v.key : "",v.width,v.height,v.depth,md::retainPortableCustomMeasure(v.measure)});
    }
    return result;
}

bool validOptions(const MarklineOptions* options) {
    return options && std::isfinite(options->width) && options->width > 0 &&
        std::isfinite(options->font_size) && options->font_size > 0 &&
        std::isfinite(options->line_height_multiple) && options->line_height_multiple >= 0 &&
        (options->font_style & ~7) == 0 && options->alignment >= MARKLINE_ALIGN_NATURAL && options->alignment <= MARKLINE_ALIGN_JUSTIFIED && validCustomViews(options->custom_views,options->custom_view_count);
}
bool validStyle(const MarklineLayoutStyle* style) {
    if (!style) return true;
    if ((style->color_mask & ~1023u) || (style->syntax_color_mask & ~1023u)) return false;
    for (double scale : style->heading_font_scales) if (!std::isfinite(scale) || scale <= 0 || scale > 32) return false;
    for (double metric : {style->heading_spacing_before, style->heading_spacing_after, style->paragraph_spacing})
        if (!std::isfinite(metric) || metric < 0 || metric > 100) return false;
    if (!std::isfinite(style->code_font_scale) || style->code_font_scale <= 0 || style->code_font_scale > 32) return false;
    for (int flag : {style->code_line_numbers, style->code_language, style->code_copy_button, style->code_wrap_lines})
        if (flag != 0 && flag != 1) return false;
    for (double metric : {style->table_border_width, style->quote_rule_width, style->list_left_padding, style->underline_width, style->underline_bottom_padding_factor, style->strike_through_width})
        if (!std::isfinite(metric) || metric < 0 || metric > 32768) return false;
    for (const auto& insets : {style->table_cell_insets, style->quote_content_insets, style->code_content_insets})
        for (double metric : {insets.top, insets.left, insets.bottom, insets.right})
            if (!std::isfinite(metric) || metric < 0 || metric > 32768) return false;
    return true;
}
std::shared_ptr<const md::MarkdownLayoutStyle> layoutStyle(const MarklineLayoutStyle* options) {
    auto style = md::MLLayoutConfig::Instance().snapshot();
    if (options) {
        std::copy(options->heading_font_scales, options->heading_font_scales + 6, style.typography.headingFontScales.begin());
        style.typography.headingSpacingBeforeFactor = options->heading_spacing_before;
        style.typography.headingSpacingAfterFactor = options->heading_spacing_after;
        style.typography.paragraphSpacingFactor = options->paragraph_spacing;
        style.typography.codeBlockFontScale = options->code_font_scale;
        style.showsCodeBlockLineNumbers = options->code_line_numbers;
        style.showsCodeBlockLanguage = options->code_language;
        style.showsCodeBlockCopyButton = options->code_copy_button;
        style.wrapsCodeBlockLines = options->code_wrap_lines;
        if (options->color_mask & (1u << 0)) style.tableBackgroundRGBA = options->colors[0];
        if (options->color_mask & (1u << 1)) style.tableHeaderBackgroundRGBA = options->colors[1];
        if (options->color_mask & (1u << 2)) style.tableBorderColor = std::make_shared<md::PortableColor>(options->colors[2]);
        if (options->color_mask & (1u << 3)) style.quoteRuleColor = std::make_shared<md::PortableColor>(options->colors[3]);
        if (options->color_mask & (1u << 4)) style.quoteForegroundColor = std::make_shared<md::PortableColor>(options->colors[4]);
        if (options->color_mask & (1u << 5)) style.codeBackgroundColor = std::make_shared<md::PortableColor>(options->colors[5]);
        if (options->color_mask & (1u << 6)) style.linkForegroundColor = std::make_shared<md::PortableColor>(options->colors[6]);
        if (options->color_mask & (1u << 7)) style.underlineColor = std::make_shared<md::PortableColor>(options->colors[7]);
        if (options->color_mask & (1u << 8)) style.strikeThroughColor = std::make_shared<md::PortableColor>(options->colors[8]);
        if (options->color_mask & (1u << 9)) style.codeLineNumberRGBA = options->colors[9];
        for (size_t i = 0; i < 10; ++i) if (options->syntax_color_mask & (1u << i)) style.codeTokenColors[i] = options->syntax_colors[i];
        style.tableBorderWidth = options->table_border_width;
        style.quoteRuleWidth = options->quote_rule_width;
        style.listLeftPadding = options->list_left_padding;
        style.underlineWidth = options->underline_width;
        style.underlineBottomPaddingFactor = options->underline_bottom_padding_factor;
        style.strikeThroughWidth = options->strike_through_width;
        style.tableCellInsets = {options->table_cell_insets.top, options->table_cell_insets.left, options->table_cell_insets.bottom, options->table_cell_insets.right};
        style.quoteContentInsets = {options->quote_content_insets.top, options->quote_content_insets.left, options->quote_content_insets.bottom, options->quote_content_insets.right};
        style.codeContentInsets = {options->code_content_insets.top, options->code_content_insets.left, options->code_content_insets.bottom, options->code_content_insets.right};

    }
    return std::make_shared<const md::MarkdownLayoutStyle>(std::move(style));
}
bool validSource(const uint8_t* bytes, size_t length) {
    return (bytes || !length) && length <= md::ParserLimits{}.maxInputBytes;
}
bool validContainers(const MarklineContainerDefinition* values, size_t count) {
    if ((!values && count) || count > 1024) return false;
    size_t total = 0;
    for (size_t i=0;i<count;++i) {
        const auto& v=values[i];
        if (!v.tag || !*v.tag || !v.key || !*v.key || !v.region || !*v.region || !validSource(v.markdown,v.markdown_length)) return false;
        total += v.markdown_length; if (total > md::ParserLimits{}.maxInputBytes) return false;
        for (const char* c=v.tag;*c;++c) if (!((*c>='a'&&*c<='z')||(*c>='0'&&*c<='9')||*c=='-')) return false;
        if (*v.tag<'a'||*v.tag>'z') return false;
        for (double n : {v.chrome_insets.top,v.chrome_insets.left,v.chrome_insets.bottom,v.chrome_insets.right})
            if (!std::isfinite(n)||n<0||n>32768) return false;
        for (size_t j=0;j<i;++j) if (std::strcmp(values[j].tag,v.tag)==0 && std::strcmp(values[j].key,v.key)==0) return false;
    }
    return true;
}
bool customKindsConflict(const MarklineOptions& options, const MarklineContainerDefinition* containers, size_t count) {
    for (size_t i=0;i<count;++i) for (size_t j=0;j<options.custom_view_count;++j)
        if (std::strcmp(containers[i].tag,options.custom_views[j].tag)==0 && options.custom_views[j].key && std::strcmp(containers[i].key,options.custom_views[j].key)==0) return true;
    return false;
}
md::PortableContainerDefinitions copyContainers(const MarklineContainerDefinition* values, size_t count) {
    auto out=std::make_shared<std::vector<md::PortableContainerDefinition>>(); out->reserve(count);
    for (size_t i=0;i<count;++i) {
        const auto& v=values[i]; md::PortableContainerDefinition definition;
        definition.tag=v.tag; definition.key=v.key; definition.region=v.region;
        if (v.markdown_length) definition.markdown.assign(reinterpret_cast<const char*>(v.markdown),v.markdown_length);
        definition.chromeInsets={v.chrome_insets.top,v.chrome_insets.left,v.chrome_insets.bottom,v.chrome_insets.right};
        out->push_back(std::move(definition));
    }
    return out;
}
std::string text(const uint8_t* bytes, size_t length) {
    return length ? std::string(reinterpret_cast<const char*>(bytes), length) : std::string();
}
std::shared_ptr<md::RenderDocumentBuilder> builderFor(const std::shared_ptr<const md::PortableFontCollection>& fonts,
    const MarklineOptions& options, std::shared_ptr<md::ParagraphLayoutRuntime>& runtime) {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = options.width;
    param->fontSize = options.font_size;
    param->lineHeightMultiple = options.line_height_multiple;
    param->fontName = options.font_family && *options.font_family ? options.font_family : fonts->primaryFamily();
    param->style = options.font_style;
    param->enableRTL = options.right_to_left != 0;
    param->enableMath = options.enable_math != 0;
    param->align = static_cast<md::Align>(options.alignment);
    param->normalize();
    runtime = fonts->createLayoutRuntime(static_cast<int>(param->fontSize));
    auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
    builder->setParagraphLayoutRuntime(runtime);
    return builder;
}
MarklineStatus updateStream(MarklineStream* stream, const uint8_t* bytes, size_t length,
    md::StreamUpdateKind kind, MarklineStreamUpdate* update,
    const md::PortableContainerDefinitions* containers = nullptr) {
    if (update) *update = {};
    if (!stream || !update || !validSource(bytes, length)) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        std::lock_guard<std::mutex> lock(stream->mutex);
        if (stream->session.closed()) return MARKLINE_CLOSED;
        if (kind == md::StreamUpdateKind::Append &&
            length > md::ParserLimits{}.maxInputBytes - stream->session.contentSize()) return MARKLINE_INVALID_ARGUMENT;
        md::PortablePlatformScope scope(stream->fonts);
        // Declaration changes invalidate parsing and layout together. Build with a
        // fresh context; never mutate a baseline or chrome retained by old documents.
        std::unique_ptr<md::StreamDocumentBuildContext> candidate;
        if (containers) {
            if (stream->customViews) for (const auto& container : **containers) for (const auto& view : *stream->customViews)
                if (container.tag==view.tag && container.key==view.key) return MARKLINE_INVALID_ARGUMENT;
            auto runtime = stream->fonts->createLayoutRuntime(static_cast<int>(stream->parameters->fontSize));
            auto builder = std::make_shared<md::RenderDocumentBuilder>(std::make_shared<md::MLBuildParam>(*stream->parameters));
            builder->setParagraphLayoutRuntime(runtime);
            builder->setLayoutStyle(*stream->style);
            md::configurePortableContainers(*builder, *containers, stream->customViews);
            const auto fonts = stream->fonts;
            const int fontSize = static_cast<int>(stream->parameters->fontSize);
            candidate.reset(new md::StreamDocumentBuildContext(std::move(builder), runtime,
                [fonts, fontSize] { return fonts->createLayoutRuntime(fontSize); }));
        }
        auto* context = candidate ? candidate.get() : stream->context.get();
        md::StreamRenderRequest request;
        {
            std::lock_guard<std::mutex> inputLock(stream->inputMutex);
            if (stream->session.closed()) return MARKLINE_CLOSED;
            if (kind == md::StreamUpdateKind::Append &&
                length > md::ParserLimits{}.maxInputBytes - stream->session.contentSize()) return MARKLINE_INVALID_ARGUMENT;
            // Declaration replacement captures the source under the input lock.
            // It must not overwrite an append accepted while waiting for a build.
            request = containers ? stream->session.replace(stream->session.content()) :
                (kind == md::StreamUpdateKind::Finish ? stream->session.finish() :
                (kind == md::StreamUpdateKind::Replace ? stream->session.replace(text(bytes, length)) : stream->session.append(text(bytes, length))));
        }
        if (!request.valid()) return MARKLINE_CLOSED;
        md::StreamPreparedDocument prepared;
        auto result = stream->session.render(request, [&](const std::string& source, uint64_t revision) {
            prepared = context->prepare(source, revision, stream->session);
            return prepared.document;
        });
        update->revision = result.revision();
        update->final_update = result.finalUpdate() ? 1 : 0;
        if (!result.published()) return MARKLINE_BUILD_FAILED;
        auto owned = std::unique_ptr<MarklineDocument>(new MarklineDocument(result.document(), stream->fonts, stream->parameters, prepared.resourceGeneration, containers ? *containers : stream->containers, stream->customViews));
        owned->style = stream->style;
        context->commit(prepared);
        if (candidate) {
            stream->context = std::move(candidate);
            stream->containers = *containers;
        }
        update->document = owned.release();
        return MARKLINE_OK;
    });
}
MarklineStatus rebuildDocument(const MarklineDocument* document, double width, MarklineDocument** rebuilt) {
    if (rebuilt) *rebuilt = nullptr;
    if (!document || !rebuilt || !std::isfinite(width) || width < 1 || width > 32768) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        md::PortablePlatformScope scope(document->fonts);
        auto parameters = std::make_shared<md::MLBuildParam>(*document->parameters);
        parameters->maxWidth = width;
        auto builder = std::make_shared<md::RenderDocumentBuilder>(parameters);
        builder->setParagraphLayoutRuntime(document->fonts->createLayoutRuntime(static_cast<int>(document->parameters->fontSize)));
        const auto resourceGeneration = md::ResourceSizeRegistry::shared().generation();
        if (document->style) builder->setLayoutStyle(*document->style);
        md::configurePortableContainers(*builder,document->containers,document->customViews);
        const auto sourceEnd = document->document->getPresentationSourceEnd();
        auto result = builder->build(document->document->getSourceContent(), sourceEnd < 0 ? std::string::npos : static_cast<size_t>(sourceEnd));
        if (!result) return MARKLINE_BUILD_FAILED;
        *rebuilt = new MarklineDocument(std::move(result), document->fonts, builder->buildParam(), resourceGeneration, document->containers, document->customViews);
        (*rebuilt)->style = document->style;
        return MARKLINE_OK;
    });
}
} // namespace

extern "C" {
uint32_t markline_abi_version(void) { return 8; }
void markline_options_init(MarklineOptions* options) {
    if (options) *options = {320, 16, 0.35, nullptr, 0, 0, 0, MARKLINE_ALIGN_NATURAL, nullptr, 0};
}
MarklineStatus markline_engine_create(const MarklineFontSource* sources, size_t count, MarklineEngine** engine) {
    if (engine) *engine = nullptr;
    if (!engine || !sources || !count || count > 256) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        std::vector<md::HarfBuzzFontBlob> fonts;
        fonts.reserve(count);
        for (size_t i = 0; i < count; ++i) {
            const auto& source = sources[i];
            if (!source.family || !*source.family || !source.data || !source.size || source.size > UINT32_MAX ||
                (source.style & ~7) != 0) return MARKLINE_INVALID_ARGUMENT;
            md::HarfBuzzFontBlob font;
            font.familyName = source.family;
            font.fontStyle = source.style;
            font.faceIndex = source.face_index;
            font.data.assign(source.data, source.data + source.size);
            fonts.push_back(std::move(font));
        }
        auto fontsSnapshot = md::PortableFontCollection::create(std::move(fonts));
        if (!fontsSnapshot) return MARKLINE_INVALID_FONT;
        auto owned = std::unique_ptr<MarklineEngine>(new MarklineEngine{std::move(fontsSnapshot)});
        *engine = owned.release();
        return MARKLINE_OK;
    });
}
MarklineStatus markline_engine_create_system(MarklineEngine** engine) {
    if (!engine) return MARKLINE_INVALID_ARGUMENT;
    *engine = nullptr;
    return protect([&]() -> MarklineStatus {
        auto fonts = md::PortableFontCollection::createSystem();
        if (!fonts) return MARKLINE_INVALID_FONT;
        auto owned = std::unique_ptr<MarklineEngine>(new MarklineEngine{std::move(fonts)});
        *engine = owned.release();
        return MARKLINE_OK;
    });
}
void markline_engine_release(MarklineEngine* engine) { delete engine; }
void markline_layout_style_init(MarklineLayoutStyle* style) {
    if (style) *style = {{1.5, 1.375, 1.25, 1.125, 1, 1}, 1, 0.3, 0.65, 0.9, 1, 0, 0, 0, 1, 4, 0, 1, 1, 1, {5, 8, 5, 8}, {4, 8, 4, 0}, {0, 0, 0, 0}};
}
MarklineStatus markline_document_build(const MarklineEngine* engine, const MarklineOptions* options,
    const uint8_t* bytes, size_t length, MarklineDocument** document) {
    return markline_document_build_styled(engine, options, nullptr, bytes, length, document);
}
MarklineStatus markline_document_build_styled(const MarklineEngine* engine, const MarklineOptions* options,
    const MarklineLayoutStyle* style, const uint8_t* bytes, size_t length, MarklineDocument** document) {
    return markline_document_build_containers(engine,options,style,nullptr,0,bytes,length,document);
}
MarklineStatus markline_document_build_containers(const MarklineEngine* engine, const MarklineOptions* options,
    const MarklineLayoutStyle* style, const MarklineContainerDefinition* containers, size_t count,
    const uint8_t* bytes, size_t length, MarklineDocument** document) {
    if (document) *document = nullptr;
    if (!engine || !document || !validOptions(options) || !validStyle(style) || !validContainers(containers,count) || customKindsConflict(*options,containers,count) || !validSource(bytes, length)) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        md::PortablePlatformScope scope(engine->fonts);
        std::shared_ptr<md::ParagraphLayoutRuntime> runtime;
        auto builder = builderFor(engine->fonts, *options, runtime);
        const auto capturedStyle = layoutStyle(style); builder->setLayoutStyle(*capturedStyle);
        const auto capturedContainers=copyContainers(containers,count);
        const auto capturedViews=copyCustomViews(*options);
        md::configurePortableContainers(*builder,capturedContainers,capturedViews);
        const auto resourceGeneration = md::ResourceSizeRegistry::shared().generation();
        auto built = builder->build(text(bytes, length));
        if (!built) return MARKLINE_BUILD_FAILED;
        *document = new MarklineDocument(std::move(built), engine->fonts, builder->buildParam(), resourceGeneration, capturedContainers, capturedViews);
        (*document)->style = capturedStyle;
        return MARKLINE_OK;
    });
}
MarklineDocument* markline_document_retain(MarklineDocument* document) {
    if (document) document->references.fetch_add(1, std::memory_order_relaxed);
    return document;
}
void markline_document_release(MarklineDocument* document) {
    if (document && document->references.fetch_sub(1, std::memory_order_acq_rel) == 1) delete document;
}
MarklineStatus markline_document_size(const MarklineDocument* document, MarklineDocumentSize* size) {
    if (!document || !size) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        *size = {static_cast<double>(document->document->getDocumentWidth()), static_cast<double>(document->document->getDocumentHeight())};
        return MARKLINE_OK;
    });
}
MarklineStatus markline_document_copy_text(const MarklineDocument* document, int32_t sourceText,
    char* buffer, size_t capacity, size_t* required) {
    if (!document || !required || (!buffer && capacity) || (sourceText != 0 && sourceText != 1)) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        auto value = sourceText ? document->document->getSourceContent() : document->document->getRawContent();
        *required = value.size() + 1;
        if (!buffer && !capacity) return MARKLINE_OK;
        if (capacity < *required) return MARKLINE_BUFFER_TOO_SMALL;
        std::memcpy(buffer, value.c_str(), *required);
        return MARKLINE_OK;
    });
}
MarklineStatus markline_document_accessibility_count(const MarklineDocument* document, size_t* count) {
    if (!document || !count) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        *count = accessibilityFor(*document).nodes.size();
        return MARKLINE_OK;
    });
}
MarklineStatus markline_document_accessibility_node(const MarklineDocument* document,
    size_t index, MarklineAccessibilityNodeView* node) {
    if (!document || !node) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        const auto& nodes = accessibilityFor(*document).nodes;
        if (index >= nodes.size()) return MARKLINE_INVALID_ARGUMENT;
        const auto& n = nodes[index];
        *node = {n.rect.x, n.rect.y, n.rect.width, n.rect.height,
            n.label.data(), n.label.size(), n.blockContainerId.data(), n.blockContainerId.size(),
            n.id, static_cast<int32_t>(n.role), n.headingLevel, n.checked ? 1 : 0, n.url.data(), n.url.size()};
        return MARKLINE_OK;
    });
}
MarklineStatus markline_document_activate(const MarklineDocument* document, double x, double y,
    int32_t target, int32_t origin, MarklineActivation** activation) {
    if (activation) *activation = nullptr;
    if (!document || !activation || !std::isfinite(x) || !std::isfinite(y) || target < -1 || origin < 0 || origin > 2)
        return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        auto event = target < 0 ? document->document->createActivateEvent(x, y, static_cast<md::EventOrigin>(origin)) :
            document->document->createActivateEventForTarget(target, static_cast<md::EventOrigin>(origin));
        if (!event || !event->target().valid()) return MARKLINE_OK;
        auto out = std::unique_ptr<MarklineActivation>(new MarklineActivation());
        out->event = std::move(event);
        const auto& path = out->event->path().nodeIdentifiers();
        out->path.assign(path.begin(), path.end());
        *activation = out.release(); return MARKLINE_OK;
    });
}
MarklineStatus markline_document_activate_reading_node(const MarklineDocument* document,
    int32_t identifier, MarklineActivation** activation) {
    if (activation) *activation=nullptr;
    if (!document || !activation || identifier<0) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        const auto* node=accessibilityFor(*document).nodeById(identifier);
        if (!node || node->targetIdentifier<0 ||
            (!node->supportsAction(md::AccessibilityAction::Activate) &&
             !node->supportsAction(md::AccessibilityAction::Open) &&
             !node->supportsAction(md::AccessibilityAction::Toggle))) return MARKLINE_OK;
        return markline_document_activate(document,0,0,node->targetIdentifier,
            static_cast<int32_t>(md::EventOrigin::Accessibility),activation);
    });
}
MarklineStatus markline_activation_view(const MarklineActivation* activation, MarklineActivationView* view) {
    if (!activation || !view) return MARKLINE_INVALID_ARGUMENT;
    const auto& e = *activation->event; const auto& t = e.target();
    *view = {e.sequence(), e.documentGeneration(), e.documentPoint().x(), e.documentPoint().y(),
        t.identifier(), t.parentIdentifier(), static_cast<int32_t>(t.role()), static_cast<int32_t>(e.origin()),
        t.sourceRange().start, t.sourceRange().end,
        t.url().data(), t.url().size(), t.label().data(), t.label().size(), t.taskMark().data(), t.taskMark().size(),
        activation->path.data(), activation->path.size()};
    return MARKLINE_OK;
}
MarklineStatus markline_document_complete_activation(const MarklineDocument* document,
    const MarklineActivation* activation, int32_t disposition, MarklineActionDecision* decision) {
    if (!document || !activation || !decision || disposition < 0 || disposition > 2) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        const auto result = document->document->completeActivateEvent(*activation->event, static_cast<md::EventDisposition>(disposition));
        *decision = {static_cast<int32_t>(result.status()), static_cast<int32_t>(result.action().kind()), result.shouldExecute() ? 1 : 0};
        return MARKLINE_OK;
    });
}
void markline_activation_release(MarklineActivation* activation) { delete activation; }

MarklineStatus markline_document_hit_link(const MarklineDocument* document, double x, double y, int32_t* index) {
    if (index) *index = -1;
    if (!document || !index || !std::isfinite(x) || !std::isfinite(y)) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        const auto tree = document->document->getRenderTree();
        md::EventTarget target;
        md::EventPath path;
        if (!tree || !tree->renderSnapshot()->targetAt(x, y, target, path) || target.url().empty()) return MARKLINE_OK;
        const auto& nodes = accessibilityFor(*document).nodes;
        for (size_t i = 0; i < nodes.size(); ++i) {
            const auto& node = nodes[i];
            if (node.role == md::AccessibilityRole::Link && node.targetIdentifier == target.identifier()) {
                *index = static_cast<int32_t>(i);
                break;
            }
        }
        return MARKLINE_OK;
    });
}
MarklineStatus markline_document_create_paint_list(const MarklineDocument* document,
    int32_t blockIndex, int32_t pinned, int32_t layer, uint32_t foreground, MarklinePaintList** list) {
    if (list) *list = nullptr;
    if (!document || !list || blockIndex < -1 || (pinned != 0 && pinned != 1) || (blockIndex == -1 && (pinned || layer)) || layer < 0 || layer > 2) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        auto plan = blockIndex == -1 ? document->document->getMainRenderPlan() :
            document->document->getBlockContainerRenderPlan(static_cast<size_t>(blockIndex), pinned != 0);
        if (!plan) return MARKLINE_INVALID_ARGUMENT;
        if (layer != 0) plan = std::make_shared<const md::RenderPlan>(md::BlockContainerPlanner::playbackLayer(*plan, static_cast<md::BlockPaintLayer>(layer)));
        auto painted = md::PortablePaintList::create(plan, document->fonts, foreground);
        if (!painted) return MARKLINE_BUILD_FAILED;
        auto owned = std::unique_ptr<MarklinePaintList>(new MarklinePaintList());
        owned->list = std::move(painted);
        *list = owned.release();
        return MARKLINE_OK;
    });
}
MarklinePaintList* markline_paint_list_retain(MarklinePaintList* list) {
    if (list) list->references.fetch_add(1, std::memory_order_relaxed);
    return list;
}
void markline_paint_list_release(MarklinePaintList* list) {
    if (list && list->references.fetch_sub(1, std::memory_order_acq_rel) == 1) delete list;
}
MarklineStatus markline_paint_list_items(const MarklinePaintList* list,
    const MarklinePaintItem** items, size_t* count, size_t* resourceCount) {
    if (!list || !items || !count || !resourceCount) return MARKLINE_INVALID_ARGUMENT;
    *items = list->list->items.data(); *count = list->list->items.size();
    *resourceCount = list->list->resources.size();
    return MARKLINE_OK;
}
MarklineStatus markline_paint_list_resource(const MarklinePaintList* list, size_t index, MarklinePaintResourceView* resource) {
    if (!list || !resource || index >= list->list->resources.size()) return MARKLINE_INVALID_ARGUMENT;
    const auto& value = list->list->resources[index];
    *resource = {value.commands.data(), value.commands.size(), value.png.data(), value.png.size()};
    return MARKLINE_OK;
}
MarklineStatus markline_document_block_count(const MarklineDocument* document, size_t* count) {
    if (!document || !count) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        const auto split = document->document->getBlockContainerRenderPlanSplit();
        *count = split ? split->containers.size() : 0;
        return MARKLINE_OK;
    });
}
MarklineStatus markline_document_block(const MarklineDocument* document, size_t index, MarklineBlockView* block) {
    if (!document || !block) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        const auto split = document->document->getBlockContainerRenderPlanSplit();
        if (!split || index >= split->containers.size()) return MARKLINE_INVALID_ARGUMENT;
        const auto& spec = split->containers[index].spec;
        *block = {};
        block->x = spec.frame.x; block->y = spec.frame.y;
        block->width = spec.frame.width; block->height = spec.frame.height;
        block->content_width = spec.viewport.contentRect.width; block->content_height = spec.viewport.contentRect.height;
        block->pinned_leading_width = spec.pinnedLeadingWidth; block->header_height = spec.headerHeight;
        block->offset_x = spec.viewport.offset.x; block->offset_y = spec.viewport.offset.y;
        block->identifier = spec.identifier.data(); block->identifier_length = spec.identifier.size();
        block->code_language = spec.codeLanguage.data(); block->code_language_length = spec.codeLanguage.size();
        block->code_text = spec.codeText().data(); block->code_text_length = spec.codeText().size();
        block->kind = static_cast<int32_t>(spec.kind);
        block->shows_code_language = spec.showsCodeLanguage; block->shows_code_copy_button = spec.showsCodeCopyButton;
        block->horizontally_scrollable = spec.viewport.horizontallyScrollable();
        return MARKLINE_OK;
    });
}
MarklineStatus markline_document_copy_summary(const MarklineDocument* document, size_t lineLimit,
    MarklineSummaryInfo* info, char* buffer, size_t capacity, size_t* required) {
    if (!document || !info || !required || (!buffer && capacity)) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        const auto summary = document->document->summarize(lineLimit);
        *info = {summary.contentHeight, summary.lineCount, summary.truncated ? 1 : 0};
        *required = summary.text.size() + 1;
        if (!buffer && !capacity) return MARKLINE_OK;
        if (capacity < *required) return MARKLINE_BUFFER_TOO_SMALL;
        std::memcpy(buffer, summary.text.c_str(), *required);
        return MARKLINE_OK;
    });
}

MarklineStatus markline_document_custom_view_count(const MarklineDocument* document, size_t* count) {
    if (!document || !count) return MARKLINE_INVALID_ARGUMENT;
    *count=document->customViewSnapshots.size(); return MARKLINE_OK;
}
MarklineStatus markline_document_custom_view(const MarklineDocument* document, size_t index, MarklineCustomViewView* view) {
    if (view) *view={};
    if (!document || !view || index>=document->customViewSnapshots.size()) return MARKLINE_INVALID_ARGUMENT;
    const auto& snapshot=document->customViewSnapshots[index]; *view=snapshot.geometry;
    view->identifier=snapshot.identifier.c_str();view->identifier_length=snapshot.identifier.size();
    view->tag=snapshot.tag.c_str();view->tag_length=snapshot.tag.size();
    view->key=snapshot.key.c_str();view->key_length=snapshot.key.size();
    view->block_identifier=snapshot.block.c_str();view->block_identifier_length=snapshot.block.size();
    view->attributes=snapshot.attributeViews.data();view->attribute_count=snapshot.attributeViews.size();
    return MARKLINE_OK;
}

MarklineStatus markline_document_container_count(const MarklineDocument* document, size_t* count) {
    if (!document || !count) return MARKLINE_INVALID_ARGUMENT;
    *count = document->containerSnapshots.size();
    return MARKLINE_OK;
}
MarklineStatus markline_document_container(const MarklineDocument* document, size_t index, MarklineContainerView* view) {
    if (!document || !view || index >= document->containerSnapshots.size()) return MARKLINE_INVALID_ARGUMENT;
    const auto& snapshot = document->containerSnapshots[index];
    *view = snapshot.geometry;
    view->tag = snapshot.tag.data(); view->tag_length = snapshot.tag.size();
    view->key = snapshot.key.data(); view->key_length = snapshot.key.size();
    view->region = snapshot.region.data(); view->region_length = snapshot.region.size();
    return MARKLINE_OK;
}

MarklineStatus markline_document_heading_count(const MarklineDocument* document, size_t* count) {
    if (!document || !count) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus { *count = headingsFor(*document).size(); return MARKLINE_OK; });
}
MarklineStatus markline_document_heading(const MarklineDocument* document, size_t index, MarklineHeadingView* heading) {
    if (!document || !heading) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        const auto& headings = headingsFor(*document);
        if (index >= headings.size()) return MARKLINE_INVALID_ARGUMENT;
        const auto& h = headings[index];
        *heading = {h.rect.x, h.rect.y, h.rect.width, h.rect.height,
            h.identifier.data(), h.identifier.size(), h.title.data(), h.title.size(), h.level, h.sourceRange.start, h.sourceRange.end};
        return MARKLINE_OK;
    });
}
MarklineStatus markline_document_find_text(const MarklineDocument* document, const uint8_t* query, size_t length,
    int32_t caseSensitive, size_t limit, MarklineSearchResults** results) {
    if (results) *results = nullptr;
    if (!document || !results || !validSource(query, length) || (caseSensitive != 0 && caseSensitive != 1)) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        auto owned = std::unique_ptr<MarklineSearchResults>(new MarklineSearchResults());
        owned->matches = document->document->findText(text(query, length), caseSensitive != 0, limit);
        *results = owned.release();
        return MARKLINE_OK;
    });
}
MarklineStatus markline_document_select(const MarklineDocument* document,
    double anchorX, double anchorY, double focusX, double focusY,
    int32_t mode, int32_t clamp, MarklineSelection** selection) {
    if (selection) *selection = nullptr;
    if (!document || !selection || mode < MARKLINE_SELECT_GRAPHEME || mode > MARKLINE_SELECT_ALL ||
        (clamp != 0 && clamp != 1) || !std::isfinite(anchorX) || !std::isfinite(anchorY) ||
        !std::isfinite(focusX) || !std::isfinite(focusY)) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        auto owned = std::unique_ptr<MarklineSelection>(new MarklineSelection());
        if (mode == MARKLINE_SELECT_ALL) {
            const auto tree = document->document->getRenderTree();
            if (tree && tree->renderSnapshot()) owned->snapshot = md::SelectionResolver::selectAll(
                *tree->renderSnapshot(), document->document->getSourceContent());
        } else {
            owned->snapshot = document->document->resolveSelection(anchorX, anchorY, focusX, focusY,
                mode == MARKLINE_SELECT_WORD ? md::SelectionGranularity::Word : md::SelectionGranularity::Grapheme, clamp != 0);
        }
        *selection = owned.release(); return MARKLINE_OK;
    });
}
MarklineStatus markline_selection_view(const MarklineSelection* selection, MarklineSelectionView* view) {
    if (!selection || !view) return MARKLINE_INVALID_ARGUMENT;
    const auto& s = selection->snapshot;
    const auto position = [](const md::SelectionPosition& p) -> MarklineSelectionPositionView {
        return {p.caretRect.x, p.caretRect.y, p.caretRect.width, p.caretRect.height,
            p.blockContainerId.data(), p.blockContainerId.size(), p.sourceRegionIdentifier.data(), p.sourceRegionIdentifier.size(),
            p.sourceOffset, p.sourceRegionOffset, static_cast<int32_t>(p.affinity), p.rightToLeft ? 1 : 0};
    };
    *view = {s.selectedText.data(), s.selectedText.size(), s.fragments.size(), s.sourceRange.start, s.sourceRange.end,
        s.valid() ? 1 : 0, s.backward ? 1 : 0, position(s.startPosition), position(s.endPosition)};
    return MARKLINE_OK;
}
MarklineStatus markline_selection_fragment(const MarklineSelection* selection, size_t index, MarklineTextFragmentView* fragment) {
    if (!selection || !fragment || index >= selection->snapshot.fragments.size()) return MARKLINE_INVALID_ARGUMENT;
    const auto& f = selection->snapshot.fragments[index];
    *fragment = {f.rect.x, f.rect.y, f.rect.width, f.rect.height, f.blockContainerId.data(), f.blockContainerId.size(), f.sourceRange.start, f.sourceRange.end};
    return MARKLINE_OK;
}
void markline_selection_release(MarklineSelection* selection) { delete selection; }
void markline_search_results_release(MarklineSearchResults* results) { delete results; }
MarklineStatus markline_search_results_count(const MarklineSearchResults* results, size_t* count) {
    if (!results || !count) return MARKLINE_INVALID_ARGUMENT;
    *count = results->matches.size(); return MARKLINE_OK;
}
MarklineStatus markline_search_result(const MarklineSearchResults* results, size_t index, MarklineSearchMatchView* match) {
    if (!results || !match || index >= results->matches.size()) return MARKLINE_INVALID_ARGUMENT;
    const auto& m = results->matches[index];
    *match = {m.selectedText.data(), m.selectedText.size(), m.fragments.size(), m.sourceRange.start, m.sourceRange.end};
    return MARKLINE_OK;
}
MarklineStatus markline_search_result_fragment(const MarklineSearchResults* results, size_t index,
    size_t fragmentIndex, MarklineTextFragmentView* fragment) {
    if (!results || !fragment || index >= results->matches.size() || fragmentIndex >= results->matches[index].fragments.size()) return MARKLINE_INVALID_ARGUMENT;
    const auto& f = results->matches[index].fragments[fragmentIndex];
    *fragment = {f.rect.x, f.rect.y, f.rect.width, f.rect.height, f.blockContainerId.data(), f.blockContainerId.size(), f.sourceRange.start, f.sourceRange.end};
    return MARKLINE_OK;
}
MarklineStatus markline_document_image_count(const MarklineDocument* document, size_t* count) {
    if (!document || !count) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        prepareImages(*document);
        *count = document->imageIndices.size();
        return MARKLINE_OK;
    });
}
MarklineStatus markline_document_image(const MarklineDocument* document, size_t index, MarklineImageView* image) {
    if (!document || !image) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        const auto* n = imageFor(*document, index);
        if (!n) return MARKLINE_INVALID_ARGUMENT;
        const auto& url = imageUrl(*n);
        const auto& label = n->accessibilityLabel.empty() ? n->textData().text : n->accessibilityLabel;
        *image = {n->rect.x, n->rect.y, n->rect.width, n->rect.height,
            url.data(), url.size(), label.data(), label.size(),
            n->blockContainerId.data(), n->blockContainerId.size(), n->sourceRange.start, n->sourceRange.end};
        return MARKLINE_OK;
    });
}
MarklineStatus markline_document_publish_image_size(const MarklineDocument* document,
    size_t index, double width, double height, int32_t* changed) {
    if (changed) *changed = 0;
    if (!document || !changed || !std::isfinite(width) || !std::isfinite(height) || width <= 0 || height <= 0)
        return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        const auto* image = imageFor(*document, index);
        if (!image) return MARKLINE_INVALID_ARGUMENT;
        md::ResourceSizeRegistry::shared().publish(imageUrl(*image), {width, height, 0});
        *changed = document->resourceGeneration != md::ResourceSizeRegistry::shared().generation() ? 1 : 0;
        return MARKLINE_OK;
    });
}
MarklineStatus markline_document_rebuild_resources(const MarklineDocument* document, MarklineDocument** rebuilt) {
    return rebuildDocument(document, document ? document->parameters->maxWidth : 0, rebuilt);
}
MarklineStatus markline_document_relayout(const MarklineDocument* document, double width, MarklineDocument** rebuilt) {
    return rebuildDocument(document, width, rebuilt);
}
MarklineStatus markline_document_prepare_playback(const MarklineDocument* document) {
    if (!document) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() { document->document->playbackFrame(0, -1, false); return MARKLINE_OK; });
}
MarklineStatus markline_document_playback_frame(const MarklineDocument* document,
    double progress, int32_t resumeSource, int32_t includeText, MarklinePlaybackFrame** frame) {
    if (frame) *frame = nullptr;
    if (!document || !frame || std::isnan(progress) || resumeSource < -1 ||
        (includeText != 0 && includeText != 1)) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() {
        auto native = document->document->playbackFrame(progress, resumeSource, includeText != 0);
        std::unique_ptr<MarklinePlaybackFrame> out(new MarklinePlaybackFrame);
        out->view.progress = native.progress; out->view.total = native.total;
        out->view.next_progress = native.nextProgress; out->view.content_height = native.contentHeight;
        out->view.row_top = native.rowTop; out->view.source_end = native.sourceEnd; out->view.complete = native.complete;
        out->activeBlock = std::move(native.activeBlockContainerId); out->text = std::move(native.text);
        out->clips.reserve(native.clips.size()); out->chrome.reserve(native.chromeClips.size());
        for (const auto& rect : native.clips) out->clips.push_back({rect.x, rect.y, rect.width, rect.height});
        for (const auto& rect : native.chromeClips) out->chrome.push_back({rect.x, rect.y, rect.width, rect.height});
        out->view.clips = out->clips.data(); out->view.clip_count = out->clips.size();
        out->view.chrome_clips = out->chrome.data(); out->view.chrome_clip_count = out->chrome.size();
        out->view.active_block_identifier = out->activeBlock.data(); out->view.active_block_identifier_length = out->activeBlock.size();
        out->view.text = out->text.data(); out->view.text_length = out->text.size();
        *frame = out.release(); return MARKLINE_OK;
    });
}
MarklineStatus markline_playback_frame_view(const MarklinePlaybackFrame* frame, MarklinePlaybackFrameView* view) {
    if (view) *view = {};
    if (!frame || !view) return MARKLINE_INVALID_ARGUMENT;
    *view = frame->view; return MARKLINE_OK;
}
void markline_playback_frame_release(MarklinePlaybackFrame* frame) { delete frame; }
MarklineStatus markline_document_advance_playback(const MarklineDocument* document,
    double progress, double budget, const MarklinePlaybackViewport* viewports, size_t count, double* advanced) {
    if (advanced) *advanced = 0;
    if (!document || !advanced || std::isnan(progress) || !std::isfinite(budget) || budget < 0 ||
        (!viewports && count)) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() {
        std::vector<md::PlaybackViewport> overrides;
        if (count) {
            const auto split = document->document->getBlockContainerRenderPlanSplit();
            if (!split || count > split->containers.size()) return MARKLINE_INVALID_ARGUMENT;
            overrides.reserve(count);
            for (size_t i = 0; i < count; ++i) {
                const auto& viewport = viewports[i];
                if (viewport.block_index >= split->containers.size() || !std::isfinite(viewport.offset_x) || viewport.offset_x < 0)
                    return MARKLINE_INVALID_ARGUMENT;
                const auto& spec = split->containers[viewport.block_index].spec;
                overrides.push_back({spec.identifier, spec.frame.x + viewport.offset_x + spec.pinnedLeadingWidth,
                    spec.frame.x + viewport.offset_x + spec.viewport.viewportRect.width});
            }
        }
        *advanced = document->document->advancePlaybackProgress(progress, budget, overrides); return MARKLINE_OK;
    });
}
MarklineStatus markline_document_source_extends(const MarklineDocument* document,
    const MarklineDocument* previous, int32_t* extends) {
    if (extends) *extends = 0;
    if (!document || !previous || !extends) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() { *extends = document->document->sourceExtends(*previous->document); return MARKLINE_OK; });
}

MarklineStatus markline_stream_create(const MarklineEngine* engine, const MarklineOptions* options, MarklineStream** stream) {
    return markline_stream_create_styled(engine, options, nullptr, stream);
}
MarklineStatus markline_stream_create_styled(const MarklineEngine* engine, const MarklineOptions* options,
    const MarklineLayoutStyle* style, MarklineStream** stream) {
    return markline_stream_create_containers(engine,options,style,nullptr,0,stream);
}
MarklineStatus markline_stream_create_containers(const MarklineEngine* engine, const MarklineOptions* options,
    const MarklineLayoutStyle* style, const MarklineContainerDefinition* containers, size_t count, MarklineStream** stream) {
    if (stream) *stream = nullptr;
    if (!engine || !stream || !validOptions(options) || !validStyle(style) || !validContainers(containers,count) || customKindsConflict(*options,containers,count)) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        md::PortablePlatformScope scope(engine->fonts);
        std::shared_ptr<md::ParagraphLayoutRuntime> runtime;
        auto builder = builderFor(engine->fonts, *options, runtime);
        auto owned = std::unique_ptr<MarklineStream>(new MarklineStream());
        owned->style = layoutStyle(style); builder->setLayoutStyle(*owned->style);
        owned->containers=copyContainers(containers,count); owned->customViews=copyCustomViews(*options);
        md::configurePortableContainers(*builder,owned->containers,owned->customViews);
        owned->fonts = engine->fonts;
        owned->parameters = builder->buildParam();
        auto fonts = engine->fonts;
        const int fontSize = static_cast<int>(builder->buildParam()->fontSize);
        owned->context.reset(new md::StreamDocumentBuildContext(std::move(builder), runtime,
            [fonts, fontSize] { return fonts->createLayoutRuntime(fontSize); }));
        *stream = owned.release();
        return MARKLINE_OK;
    });
}
MarklineStatus markline_stream_append(MarklineStream* stream, const uint8_t* bytes, size_t length, MarklineStreamUpdate* update) {
    return updateStream(stream, bytes, length, md::StreamUpdateKind::Append, update);
}
MarklineStatus markline_stream_replace(MarklineStream* stream, const uint8_t* bytes, size_t length, MarklineStreamUpdate* update) {
    return updateStream(stream, bytes, length, md::StreamUpdateKind::Replace, update);
}
MarklineStatus markline_stream_update_containers(MarklineStream* stream,
    const MarklineContainerDefinition* containers, size_t count, MarklineStreamUpdate* update) {
    if (update) *update = {};
    if (!stream || !update || !validContainers(containers, count)) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() {
        const auto captured = copyContainers(containers, count);
        return updateStream(stream, nullptr, 0, md::StreamUpdateKind::Append, update, &captured);
    });
}
MarklineStatus markline_stream_finish(MarklineStream* stream, MarklineStreamUpdate* update) {
    return updateStream(stream, nullptr, 0, md::StreamUpdateKind::Finish, update);
}
MarklineStatus markline_stream_configure_scheduling(MarklineStream* stream, int32_t policy, uint32_t interval_milliseconds) {
    if (!stream || policy < 0 || policy > 2 || interval_milliseconds > 1000) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        std::lock_guard<std::mutex> lock(stream->inputMutex);
        const md::StreamBuildSchedulingOptions options{static_cast<md::StreamBuildSchedulingPolicy>(policy), interval_milliseconds};
        return stream->session.configureScheduling(options) ? MARKLINE_OK : MARKLINE_INVALID_ARGUMENT;
    });
}
MarklineStatus markline_stream_submit(MarklineStream* stream, int32_t kind,
    const uint8_t* bytes, size_t length, uint64_t* revision) {
    if (revision) *revision = 0;
    if (!stream || !revision || kind < 0 || kind > 2 || !validSource(bytes, length) || (kind == 2 && length))
        return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        std::lock_guard<std::mutex> lock(stream->inputMutex);
        if (stream->session.closed()) return MARKLINE_CLOSED;
        if (kind == 0 && length > md::ParserLimits{}.maxInputBytes - stream->session.contentSize()) return MARKLINE_INVALID_ARGUMENT;
        const auto request = kind == 2 ? stream->session.finish() :
            (kind == 1 ? stream->session.replace(text(bytes, length)) : stream->session.append(text(bytes, length)));
        if (!request.valid()) return MARKLINE_CLOSED;
        *revision = request.revision();
        return MARKLINE_OK;
    });
}
MarklineStatus markline_stream_next_build_decision(const MarklineStream* stream, int32_t* decision, uint32_t* delay_ms) {
    if (!stream || !decision || !delay_ms) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        const auto next = stream->session.nextBuildDecision();
        *decision = static_cast<int32_t>(next.kind);
        *delay_ms = next.delayMilliseconds;
        return MARKLINE_OK;
    });
}
MarklineStatus markline_stream_set_build_demand(MarklineStream* stream, int32_t needed) {
    if (!stream || (needed != 0 && needed != 1)) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus { stream->session.setBuildDemand(needed != 0); return MARKLINE_OK; });
}
MarklineStatus markline_stream_render_revision(MarklineStream* stream, uint64_t revision,
    MarklineStreamUpdate* update, int32_t* render_status) {
    if (update) *update = {};
    if (render_status) *render_status = static_cast<int32_t>(md::StreamRenderStatus::InvalidRequest);
    if (!stream || !revision || !update || !render_status) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        std::lock_guard<std::mutex> lock(stream->mutex);
        const auto request = stream->session.latestRequest(revision);
        if (!request.valid() || !stream->session.canPublishRevision(revision)) {
            update->revision = revision;
            *render_status = static_cast<int32_t>(md::StreamRenderStatus::Stale);
            return MARKLINE_OK;
        }
        md::PortablePlatformScope scope(stream->fonts);
        md::StreamPreparedDocument prepared;
        const auto result = stream->session.render(request, [&](const std::string& source, uint64_t current) {
            prepared = stream->context->prepare(source, current, stream->session);
            return prepared.document;
        });
        update->revision = result.revision();
        update->final_update = result.finalUpdate() ? 1 : 0;
        *render_status = static_cast<int32_t>(result.status());
        if (!result.published()) return MARKLINE_OK;
        auto owned = std::unique_ptr<MarklineDocument>(new MarklineDocument(result.document(), stream->fonts,
            stream->parameters, prepared.resourceGeneration, stream->containers, stream->customViews));
        owned->style = stream->style;
        stream->context->commit(prepared);
        update->document = owned.release();
        return MARKLINE_OK;
    });
}
MarklineStatus markline_stream_is_published_revision(const MarklineStream* stream, uint64_t revision, int32_t* published) {
    if (!stream || !published) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus { *published=stream->session.isPublishedRevision(revision)?1:0;return MARKLINE_OK; });
}
MarklineStatus markline_stream_cancel(MarklineStream* stream) {
    if (!stream) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus { stream->session.cancel(); return MARKLINE_OK; });
}
void markline_stream_release(MarklineStream* stream) { delete stream; }
} // extern C
