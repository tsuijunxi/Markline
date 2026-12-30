//
//  markline.cpp
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "markline.h"
#include "PortablePlatform.h"
#include "RecordingPolicy.h"
#include "PortablePaintList.h"
#include "PortableRenderAccess.h"
#include "BlockContainerMountSpec.h"
#include "RenderDocument.h"
#include "RenderDocumentBuilder.h"
#include "StreamRenderSession.h"
#include "StreamDocumentBuildContext.h"
#include "ResourceSizeRegistry.h"
#include "MLLayoutConfig.h"
#include "CustomElementView.h"
#include "PortableCustomElementProvider.h"
#include "PortableImageElement.h"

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
    struct ElementSnapshot {
        std::shared_ptr<md::PortablePreparedElementView> product;
        md::FrameRect rect;
        double baseline;
        std::string block;
        std::vector<MarklineAttributeView> attributes;
    };
    std::vector<ElementSnapshot> elementSnapshots;
    md::PortableCustomElementDefinitions customElements;
    uint32_t foreground=0xff1f2937, background=0, appearanceMask=0;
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
        md::PortableCustomElementDefinitions elements = {})
        : customElements(std::move(elements)), document(std::move(document)), fonts(std::move(fonts)),
          parameters(std::move(parameters)), resourceGeneration(resourceGeneration) {
        // Consumers keep display snapshots; the stream context separately owns
        // the reusable layout baseline until the next build or finish.
        const auto sourceTree = this->document->getRenderTree();
        if (sourceTree && sourceTree->layoutRoot()) {
            this->document = this->document->displayCopy();
            if (!this->document) throw std::runtime_error("Missing display publication");
        }
        // Reused syntax nodes may share their deferred chrome with later builds.
        // Capture geometry now, before another layout can update that chrome.
        if (!customElements || customElements->empty()) return;
        const auto tree = this->document->getRenderTree();
        if (!tree) return;
        for (const auto& item : tree->renderSnapshot()->fragments()) {
            const auto& hosted = md::customElementHostView(item.platformView);
            if (auto product = std::dynamic_pointer_cast<md::PortablePreparedElementView>(hosted)) {
                ElementSnapshot snapshot;
                snapshot.product = std::move(product); snapshot.rect = item.rect;
                snapshot.baseline = item.baseline; snapshot.block = item.blockContainerId();
                for (const auto& attr : snapshot.product->request.attributes)
                    snapshot.attributes.push_back({attr.first.data(), attr.first.size(), attr.second.data(), attr.second.size()});
                elementSnapshots.push_back(std::move(snapshot));
                continue;
            }
        }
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
struct MarklinePaintCache {
    md::PortablePathCache glyphs;
    std::map<std::pair<int32_t, bool>, md::PortablePathCache::Layer> layers;
    std::vector<uint32_t> carried;
};
struct MarklinePaintList {
    std::atomic<size_t> references{1};
    std::unique_ptr<md::PortablePaintList> list;
};
struct MarklinePaintPages {
    std::vector<MarklinePaintList*> lists;
    ~MarklinePaintPages() {
        for (auto* list : lists) markline_paint_list_release(list);
    }
};
struct MarklineStream {
    md::PortableCustomElementDefinitions customElements;
    uint32_t foreground=0xff1f2937, background=0, appearanceMask=0;
    std::shared_ptr<const md::MarkdownLayoutStyle> style;
    std::mutex mutex;
    std::mutex inputMutex;
    std::shared_ptr<const md::PortableFontCollection> fonts;
    std::shared_ptr<const md::MLBuildParam> parameters;
    md::StreamRenderSession session;
    std::unique_ptr<md::StreamDocumentBuildContext> context;
    bool preparesPlayback = false;

    // Declaration changes replace the context but keep the stream's playback policy.
    std::unique_ptr<md::StreamDocumentBuildContext> makeContext(
        std::shared_ptr<md::RenderDocumentBuilder> builder, std::shared_ptr<md::ParagraphLayoutRuntime> runtime) const {
        const int fontSize = static_cast<int>(parameters->fontSize);
        return std::unique_ptr<md::StreamDocumentBuildContext>(new md::StreamDocumentBuildContext(
            std::move(builder), std::move(runtime),
            [collection = fonts, fontSize] { return collection->createLayoutRuntime(fontSize); },
            {}, /*renderObjectReuseEnabled=*/true, preparesPlayback));
    }
};

namespace md {
MarklineEngine* portableEngineFromFonts(std::vector<HarfBuzzFontBlob> fonts) {
    if (fonts.empty() || fonts.size() > 256) return nullptr;
    for (const auto& font : fonts) {
        if (font.familyName.empty() || font.familyName.find('\0') != std::string::npos ||
            (font.fontStyle & ~7) != 0) return nullptr;
    }
    auto snapshot = PortableFontCollection::create(std::move(fonts));
    return snapshot ? new MarklineEngine{std::move(snapshot)} : nullptr;
}
bool sameBlock(const MarklineBlockView& a, const MarklineBlockView& b) {
    return a.identifier_length && a.identifier_length == b.identifier_length &&
        std::memcmp(a.identifier, b.identifier, a.identifier_length) == 0 && a.kind == b.kind &&
        a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height &&
        a.content_width == b.content_width && a.content_height == b.content_height &&
        a.pinned_leading_width == b.pinned_leading_width && a.header_height == b.header_height;
}

bool reusablePlan(const MarklineDocument* current, const MarklineDocument* previous, int32_t index, bool pinned) {
    // Compare the complete plan before splitting it into playback layers. A
    // resource-backed command may change pixels without changing geometry.
    const auto a = portableRenderPublication(current, index, pinned, 0);
    const auto b = portableRenderPublication(previous, index, pinned, 0);
    return a.fonts == b.fonts && a.plan->canReusePaint(*b.plan);
}

static uint32_t blockReuseMask(const MarklineDocument* document, const MarklineDocument* previous,
                               size_t index, const MarklineBlockView& current) {
    MarklineBlockView prior{};
    if (!previous || markline_document_block(previous, index, &prior) != MARKLINE_OK ||
        !sameBlock(current, prior)) return 0;
    const auto block = static_cast<int32_t>(index);
    uint32_t mask = reusablePlan(document, previous, block, false) ? 1u : 0u;
    if (current.pinned_leading_width > 0 && reusablePlan(document, previous, block, true)) mask |= 2u;
    return mask;
}

// Both recording backends consume immutable commands once per publication.
static std::shared_ptr<const RenderPlan> publishedPaintPlan(const MarklineDocument* document,
        int32_t blockIndex, bool pinned, int32_t layer) {
    if (blockIndex == -1) return document->document->getMainRenderPlan();
    return document->document->getBlockContainerRecordingPlan(
        static_cast<size_t>(blockIndex), pinned, static_cast<BlockPaintLayer>(layer));
}

PortableRenderPublication portableRenderPublication(const MarklineDocument* document,
    int32_t blockIndex, bool pinned, int32_t layer) {
    if (!document || blockIndex < -1 || (blockIndex == -1 && (pinned || layer)) || layer < 0 || layer > 2)
        throw std::invalid_argument("Invalid native render publication");
    auto plan = publishedPaintPlan(document, blockIndex, pinned, layer);
    if (!plan) throw std::invalid_argument("Missing native render plan");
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
                if (std::dynamic_pointer_cast<md::PortableImageElement>(md::customElementHostView(item.platformView)) && (!item.interactionData().imageResourceId.empty() ||
                    (item.role == md::HitRegionRoleImage && !item.interactionData().url.empty()))) indices.push_back(i);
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
    return image.interactionData().imageResourceId.empty() ? image.interactionData().url : image.interactionData().imageResourceId;
}
bool validOptions(const MarklineOptions* options) {
    return options && std::isfinite(options->width) && options->width > 0 &&
        std::isfinite(options->font_size) && options->font_size > 0 &&
        std::isfinite(options->line_height_multiple) && options->line_height_multiple >= 0 &&
        (options->font_style & ~7) == 0 && options->alignment >= MARKLINE_ALIGN_NATURAL && options->alignment <= MARKLINE_ALIGN_JUSTIFIED &&
        md::validPortableCustomElements(options->custom_elements, options->custom_element_count) &&
        (options->appearance_mask & ~3u) == 0 && std::isfinite(options->raster_scale) && options->raster_scale > 0 && options->raster_scale <= 16;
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
std::string text(const uint8_t* bytes, size_t length) {
    return length ? std::string(reinterpret_cast<const char*>(bytes), length) : std::string();
}
std::shared_ptr<md::Color> optionalColor(uint32_t mask,uint32_t bit,uint32_t argb) {
    return (mask&bit)?std::make_shared<md::PortableColor>(argb):nullptr;
}
std::shared_ptr<md::RenderDocumentBuilder> builderFor(const std::shared_ptr<const md::PortableFontCollection>& fonts,
    const MarklineOptions& options, std::shared_ptr<md::ParagraphLayoutRuntime>& runtime) {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = options.width;
    param->screenScale = options.raster_scale;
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
    builder->setPrefersSplitPlan(true);
    builder->setParagraphLayoutRuntime(runtime);
    builder->setRootColors(optionalColor(options.appearance_mask,1,options.foreground_argb),optionalColor(options.appearance_mask,2,options.background_argb));
    return builder;
}
MarklineStatus updateStream(MarklineStream* stream, const uint8_t* bytes, size_t length,
    md::StreamUpdateKind kind, MarklineStreamUpdate* update,
    const md::PortableCustomElementDefinitions* elements = nullptr) {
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
        if (elements) {
            auto runtime = stream->fonts->createLayoutRuntime(static_cast<int>(stream->parameters->fontSize));
            auto builder = std::make_shared<md::RenderDocumentBuilder>(std::make_shared<md::MLBuildParam>(*stream->parameters));
            builder->setPrefersSplitPlan(true);
            builder->setParagraphLayoutRuntime(runtime);
            builder->setLayoutStyle(*stream->style);
            builder->setRootColors(optionalColor(stream->appearanceMask,1,stream->foreground),optionalColor(stream->appearanceMask,2,stream->background));
            md::configurePortableCustomElements(*builder,*elements);
            candidate = stream->makeContext(std::move(builder), std::move(runtime));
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
            request = elements ? stream->session.replace(stream->session.content()) :
                (kind == md::StreamUpdateKind::Finish ? stream->session.finish() :
                (kind == md::StreamUpdateKind::Replace ? stream->session.replace(text(bytes, length)) : stream->session.append(text(bytes, length))));
        }
        if (!request.valid()) return MARKLINE_CLOSED;
        md::StreamPreparedDocument prepared;
        auto result = stream->session.render(request, [&](const std::string& source, uint64_t revision) {
            prepared = context->prepare(source, revision, stream->session);
            return request.finalUpdate() && prepared.document ? prepared.document->displayCopy() : prepared.document;
        });
        update->revision = result.revision();
        update->final_update = result.finalUpdate() ? 1 : 0;
        if (!result.published()) return MARKLINE_BUILD_FAILED;
        auto owned = std::unique_ptr<MarklineDocument>(new MarklineDocument(result.document(), stream->fonts, stream->parameters, prepared.resourceGeneration, elements ? *elements : stream->customElements));
        owned->style = stream->style;
        owned->foreground=stream->foreground; owned->background=stream->background; owned->appearanceMask=stream->appearanceMask;
        if (request.finalUpdate()) stream->context.reset();
        else context->commit(prepared);
        if (candidate && !request.finalUpdate()) {
            stream->context = std::move(candidate);
            stream->customElements = *elements;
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
        builder->setPrefersSplitPlan(true);
        builder->setParagraphLayoutRuntime(document->fonts->createLayoutRuntime(static_cast<int>(document->parameters->fontSize)));
        const auto resourceGeneration = md::ResourceSizeRegistry::shared().generation();
        if (document->style) builder->setLayoutStyle(*document->style);
        builder->setRootColors(optionalColor(document->appearanceMask,1,document->foreground),optionalColor(document->appearanceMask,2,document->background));
        md::configurePortableCustomElements(*builder,document->customElements);
        const auto sourceEnd = document->document->getPresentationSourceEnd();
        auto result = builder->build(document->document->getSourceContent(), sourceEnd < 0 ? std::string::npos : static_cast<size_t>(sourceEnd));
        if (!result) return MARKLINE_BUILD_FAILED;
        *rebuilt = new MarklineDocument(std::move(result), document->fonts, builder->buildParam(), resourceGeneration, document->customElements);
        (*rebuilt)->style = document->style;
        (*rebuilt)->foreground=document->foreground; (*rebuilt)->background=document->background; (*rebuilt)->appearanceMask=document->appearanceMask;
        return MARKLINE_OK;
    });
}
} // namespace

MarklineStatus md::portableCreateStream(const MarklineEngine* engine, const MarklineOptions* options,
    const MarklineLayoutStyle* style, bool preparesPlayback, MarklineStream** stream) {
    if (stream) *stream = nullptr;
    if (!engine || !stream || !validOptions(options) || !validStyle(style)) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        md::PortablePlatformScope scope(engine->fonts);
        std::shared_ptr<md::ParagraphLayoutRuntime> runtime;
        auto builder = builderFor(engine->fonts, *options, runtime);
        auto owned = std::unique_ptr<MarklineStream>(new MarklineStream());
        owned->style = layoutStyle(style); builder->setLayoutStyle(*owned->style);
        owned->foreground=options->foreground_argb; owned->background=options->background_argb; owned->appearanceMask=options->appearance_mask;
        owned->customElements=md::copyPortableCustomElements(options->custom_elements, options->custom_element_count);
        md::configurePortableCustomElements(*builder,owned->customElements);
        owned->fonts = engine->fonts;
        owned->parameters = builder->buildParam();
        owned->preparesPlayback = preparesPlayback;
        owned->context = owned->makeContext(std::move(builder), std::move(runtime));
        *stream = owned.release();
        return MARKLINE_OK;
    });
}

extern "C" {
uint32_t markline_abi_version(void) { return 9; }
void markline_options_init(MarklineOptions* options) {
    if (options) *options = {320, 16, 0.35, nullptr, 0, 0, 0, MARKLINE_ALIGN_NATURAL, nullptr, 0, 0xff1f2937, 0, 0, 1};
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
        auto owned = std::unique_ptr<MarklineEngine>(md::portableEngineFromFonts(std::move(fonts)));
        if (!owned) return MARKLINE_INVALID_FONT;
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
MarklineStatus markline_document_custom_element_host_count(const MarklineDocument* document, size_t* count) {
    if (!document || !count) return MARKLINE_INVALID_ARGUMENT;
    *count = document->elementSnapshots.size();
    return MARKLINE_OK;
}
MarklineStatus markline_document_custom_element_host(const MarklineDocument* document, size_t index, MarklineCustomElementHostView* output) {
    if (!document || !output || index >= document->elementSnapshots.size()) return MARKLINE_INVALID_ARGUMENT;
    const auto& snapshot = document->elementSnapshots[index];
    const auto& product = *snapshot.product;
    const auto& request = product.request;
    *output = {};
    output->input = {static_cast<int32_t>(request.key.kind), static_cast<int32_t>(request.structure),
        {request.key.tag.data(), request.key.tag.size()}, {request.body.data(), request.body.size()},
        {request.stableNodeId.data(), request.stableNodeId.size()}, snapshot.attributes.data(), snapshot.attributes.size(),
        request.sourceRange.start, request.sourceRange.end, request.displayMath ? 1 : 0};
    const auto& r = snapshot.rect; const auto& body = product.markdownRect; const auto& size = product.size;
    output->rect = {r.x,r.y,r.width,r.height}; output->markdown_rect = {body.x,body.y,body.width,body.height};
    output->prepared_size = {size.width,size.height,size.depth}; output->baseline = snapshot.baseline;
    output->product_token = product.token; output->revision = product.revision;
    output->block_identifier = {snapshot.block.data(),snapshot.block.size()};
    return MARKLINE_OK;
}
MarklineStatus markline_document_build_styled(const MarklineEngine* engine, const MarklineOptions* options,
    const MarklineLayoutStyle* style, const uint8_t* bytes, size_t length, MarklineDocument** document) {
    if (document) *document = nullptr;
    if (!engine || !document || !validOptions(options) || !validStyle(style) || !validSource(bytes, length)) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        md::PortablePlatformScope scope(engine->fonts);
        std::shared_ptr<md::ParagraphLayoutRuntime> runtime;
        auto builder = builderFor(engine->fonts, *options, runtime);
        const auto capturedStyle = layoutStyle(style); builder->setLayoutStyle(*capturedStyle);
        const auto capturedElements=md::copyPortableCustomElements(options->custom_elements, options->custom_element_count);
        md::configurePortableCustomElements(*builder,capturedElements);
        const auto resourceGeneration = md::ResourceSizeRegistry::shared().generation();
        auto built = builder->build(text(bytes, length));
        if (!built) return MARKLINE_BUILD_FAILED;
        *document = new MarklineDocument(std::move(built), engine->fonts, builder->buildParam(), resourceGeneration, capturedElements);
        (*document)->style = capturedStyle;
        (*document)->foreground=options->foreground_argb; (*document)->background=options->background_argb; (*document)->appearanceMask=options->appearance_mask;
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
MarklinePaintCache* markline_paint_cache_create(void) {
    return new (std::nothrow) MarklinePaintCache();
}
void markline_paint_cache_release(MarklinePaintCache* cache) { delete cache; }
MarklineStatus markline_paint_cache_carry_blocks(MarklinePaintCache* cache,
    const MarklinePaintCache* previous, const uint32_t* masks, size_t count,
    const uint32_t** slots, size_t* slot_count) {
    if (slots) *slots = nullptr;
    if (slot_count) *slot_count = 0;
    if (!cache || !previous || cache == previous || (!masks && count) || !slots || !slot_count)
        return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        auto& paths = cache->glyphs.paths;
        cache->carried.clear();
        for (const auto& layer : previous->layers) {
            const auto index = static_cast<size_t>(layer.first.first);
            const uint32_t bit = layer.first.second ? 2u : 1u;
            if (index >= count || !(masks[index] & bit)) continue;
            auto& current = cache->layers[layer.first];
            current.reserve(layer.second.size());
            for (const auto* glyph : layer.second) {
                auto found = paths.find(glyph->first);
                if (found == paths.end()) {
                    if (paths.size() >= md::PortablePathCache::maxPaths) continue;
                    auto entry = glyph->second;
                    cache->carried.push_back(entry.slot);
                    entry.slot = static_cast<uint32_t>(paths.size() + 1);
                    found = paths.emplace(glyph->first, entry).first;
                }
                current.push_back(&*found);
            }
        }
        *slots = cache->carried.data();
        *slot_count = cache->carried.size();
        return MARKLINE_OK;
    });
}
MarklineStatus markline_document_reusable_block(const MarklineDocument* document,
    const MarklineDocument* previous, size_t index, uint32_t* mask) {
    if (mask) *mask = 0;
    if (!mask || !document || !previous || index > INT32_MAX) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        MarklineBlockView current{};
        if (markline_document_block(document, index, &current) != MARKLINE_OK) return MARKLINE_INVALID_ARGUMENT;
        *mask = md::blockReuseMask(document, previous, index, current);
        return MARKLINE_OK;
    });
}

MarklineStatus markline_document_block_batch(const MarklineDocument* document,
    const MarklineDocument* previous, size_t count, MarklineBlockView* views, uint32_t* masks) {
    if (!document || count > INT32_MAX || (count && (!views || (previous && !masks))))
        return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        size_t size = 0;
        const auto status = markline_document_block_count(document, &size);
        if (status != MARKLINE_OK) return status;
        if (size != count) return MARKLINE_INVALID_ARGUMENT;
        for (size_t i = 0; i < count; ++i) {
            const auto result = markline_document_block(document, i, views + i);
            if (result != MARKLINE_OK) return result;
            if (masks) masks[i] = md::blockReuseMask(document, previous, i, views[i]);
        }
        return MARKLINE_OK;
    });
}

MarklineStatus markline_document_create_paint_list(const MarklineDocument* document,
    int32_t blockIndex, int32_t pinned, int32_t layer, uint32_t foreground, MarklinePaintList** list) {
    return markline_document_create_cached_paint_list(document, blockIndex, pinned, layer, foreground, nullptr, nullptr, list);
}
MarklineStatus markline_document_create_cached_paint_list(const MarklineDocument* document,
    int32_t blockIndex, int32_t pinned, int32_t layer, uint32_t foreground,
    MarklinePaintCache* cache, const MarklinePaintCache* previous, MarklinePaintList** list) {
    if (list) *list = nullptr;
    if (previous && (!cache || previous == cache)) return MARKLINE_INVALID_ARGUMENT;
    if (!document || !list || blockIndex < -1 || (pinned != 0 && pinned != 1) || (blockIndex == -1 && (pinned || layer)) || layer < 0 || layer > 2) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        auto plan = md::publishedPaintPlan(document, blockIndex, pinned != 0, layer);
        if (!plan) return MARKLINE_INVALID_ARGUMENT;
        auto painted = md::PortablePaintList::create(plan, document->fonts, foreground, nullptr,
            cache ? &cache->glyphs : nullptr, previous ? &previous->glyphs : nullptr,
            cache && blockIndex >= 0 ? &cache->layers[{blockIndex, pinned != 0}] : nullptr);
        if (!painted) return MARKLINE_BUILD_FAILED;
        auto owned = std::unique_ptr<MarklinePaintList>(new MarklinePaintList());
        owned->list = std::move(painted);
        *list = owned.release();
        return MARKLINE_OK;
    });
}
void markline_paint_pages_release(MarklinePaintPages* owner) { delete owner; }

MarklineStatus markline_document_create_paint_pages(const MarklineDocument* document, const MarklineDocument* prior,
    int32_t block, int32_t pinned, uint32_t foreground, MarklinePaintCache* cache,
    const MarklinePaintCache* previous, MarklinePaintPages** owner, MarklinePaintList* const** lists, size_t* count) {
    if (owner) *owner = nullptr;
    if (lists) *lists = nullptr;
    if (count) *count = 0;
    if (!document || !cache || cache == previous || !owner || !lists || !count ||
        bool(prior) != bool(previous) || block < -1 || (pinned != 0 && pinned != 1) ||
        (block == -1 && pinned)) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        const int layer = block < 0 ? 0 : 2;
        auto plan = md::publishedPaintPlan(document, block, pinned, layer);
        if (!plan || !plan->validationForPaint().ready()) return MARKLINE_INVALID_ARGUMENT;
        constexpr auto limit = md::RenderPlan::recordingLimit();
        const auto length = plan->commands.size();
        auto pages = std::make_unique<MarklinePaintPages>();
        // Flutter stores one list directly, without child pages. In particular,
        // a 32-line gutter cannot lend page zero to a 33-line successor.
        const auto role = pinned ? md::RecordingLayer::LineNumbers : md::RecordingLayer::Hosted;
        const auto split = [role](size_t count) {
            return count > md::recordingThreshold(role) && count > md::recordingSpan(role, count);
        };
        if (!split(length)) {
            pages->lists.resize(1);
            const auto status = markline_document_create_cached_paint_list(document, block, pinned, layer,
                foreground, cache, previous, pages->lists.data());
            if (status != MARKLINE_OK) return status;
        } else {
            bool compatible = prior && document->fonts == prior->fonts;
            if (compatible && block >= 0) {
                MarklineBlockView a{}, b{};
                compatible = markline_document_block(document, block, &a) == MARKLINE_OK &&
                    markline_document_block(prior, block, &b) == MARKLINE_OK &&
                    a.kind == b.kind && a.identifier_length && a.identifier_length == b.identifier_length &&
                    (!pinned || (b.pinned_leading_width > 0 &&
                        a.pinned_leading_width == b.pinned_leading_width)) &&
                    std::memcmp(a.identifier, b.identifier, a.identifier_length) == 0;
            }
            const auto old = compatible ? md::publishedPaintPlan(prior, block, pinned, layer) : nullptr;
            const size_t before = old ? old->commands.size() : 0;
            const size_t shared = old ? plan->sharedCommandPrefix(*old) : 0;
            pages->lists.reserve(length / limit + (pinned ? 4 : 1));
            // Null slots borrow by index. After a boundary moves the old
            // sequence is no longer aligned, even if a later span is equal.
            bool aligned = split(before);
            size_t n = 0;
            for (size_t start = 0; start < length; start += n) {
                n = md::recordingSpan(role, length - start);
                pages->lists.push_back(nullptr);
                aligned = aligned && start < before && n == md::recordingSpan(role, before - start);
                bool reuse = aligned;
                for (size_t i = start; reuse && i < start + n; ++i) {
                    const auto external = [](const md::FrameRenderCommand& c) {
                        return c.payload.platformView || c.payload.resourceSizing ||
                            c.type == md::FrameRenderCommandType::DrawCustomView;
                    };
                    reuse = !external(plan->commands.publishedAt(i)) && !external(old->commands.publishedAt(i));
                }
                if (reuse && (start + n <= shared || plan->matchesRecording(start, n, *old, start))) continue;
                auto output = std::make_unique<MarklinePaintList>();
                output->list = md::PortablePaintList::create(plan->recordingSlice(start, n, {}), document->fonts,
                    foreground, nullptr, &cache->glyphs, previous ? &previous->glyphs : nullptr,
                    block >= 0 ? &cache->layers[{block, pinned != 0}] : nullptr);
                if (!output->list) return MARKLINE_BUILD_FAILED;
                pages->lists.back() = output.release();
            }
        }
        *lists = pages->lists.data();
        *count = pages->lists.size();
        *owner = pages.release();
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
    *resource = {value.commands.data(), value.commands.size(), value.png ? value.png->data() : nullptr, value.png ? value.png->size() : 0};
    return MARKLINE_OK;
}
MarklineStatus markline_paint_list_cached_resource(const MarklinePaintList* list, size_t index,
    MarklinePaintResourceView* resource, uint32_t slots[2]) {
    if (!slots) return MARKLINE_INVALID_ARGUMENT;
    auto status = markline_paint_list_resource(list, index, resource);
    if (status != MARKLINE_OK) return status;
    const auto& value = list->list->resources[index];
    slots[0] = value.slot;
    slots[1] = value.previousSlot;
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
        const auto& label = n->interactionData().accessibilityLabel.empty() ? n->textData().text : n->interactionData().accessibilityLabel;
        *image = {n->rect.x, n->rect.y, n->rect.width, n->rect.height,
            url.data(), url.size(), label.data(), label.size(),
            n->blockContainerId().data(), n->blockContainerId().size(), n->sourceRange.start, n->sourceRange.end};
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
MarklineStatus markline_stream_create_playback(const MarklineEngine* engine, const MarklineOptions* options,
    const MarklineLayoutStyle* style, MarklineStream** stream) {
    return md::portableCreateStream(engine, options, style, true, stream);
}
MarklineStatus markline_stream_create_styled(const MarklineEngine* engine, const MarklineOptions* options,
    const MarklineLayoutStyle* style, MarklineStream** stream) {
    return md::portableCreateStream(engine, options, style, false, stream);
}
MarklineStatus markline_stream_append(MarklineStream* stream, const uint8_t* bytes, size_t length, MarklineStreamUpdate* update) {
    return updateStream(stream, bytes, length, md::StreamUpdateKind::Append, update);
}
MarklineStatus markline_stream_replace(MarklineStream* stream, const uint8_t* bytes, size_t length, MarklineStreamUpdate* update) {
    return updateStream(stream, bytes, length, md::StreamUpdateKind::Replace, update);
}
MarklineStatus markline_stream_update_custom_elements(MarklineStream* stream,
    const MarklineCustomElementDefinition* elements, size_t count, MarklineStreamUpdate* update) {
    if (update) *update = {};
    if (!stream || !update || !md::validPortableCustomElements(elements,count)) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() {
        const auto captured = md::copyPortableCustomElements(elements,count);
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
            return request.finalUpdate() && prepared.document ? prepared.document->displayCopy() : prepared.document;
        });
        update->revision = result.revision();
        update->final_update = result.finalUpdate() ? 1 : 0;
        *render_status = static_cast<int32_t>(result.status());
        if (!result.published()) return MARKLINE_OK;
        auto owned = std::unique_ptr<MarklineDocument>(new MarklineDocument(result.document(), stream->fonts,
            stream->parameters, prepared.resourceGeneration, stream->customElements));
        owned->style = stream->style;
        owned->foreground=stream->foreground; owned->background=stream->background; owned->appearanceMask=stream->appearanceMask;
        if (request.finalUpdate()) stream->context.reset();
        else stream->context->commit(prepared);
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
