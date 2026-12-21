//
//  markline.cpp
//  Markline
//
//  Created on 12/19/2026.
//

#include "markline.h"
#include "PortablePlatform.h"
#include "PortablePaintList.h"
#include "BlockContainerMountSpec.h"
#include "RenderDocument.h"
#include "RenderDocumentBuilder.h"
#include "StreamRenderSession.h"
#include "StreamDocumentBuildContext.h"
#include "ResourceSizeRegistry.h"

#include <atomic>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <utility>
#include <vector>

struct MarklineEngine {
    std::shared_ptr<const md::PortableFontCollection> fonts;
};
struct MarklineDocument {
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
    uint64_t resourceGeneration = 0;
    MarklineDocument(std::shared_ptr<md::RenderDocument> document, std::shared_ptr<const md::PortableFontCollection> fonts,
        std::shared_ptr<const md::MLBuildParam> parameters, uint64_t resourceGeneration)
        : document(std::move(document)), fonts(std::move(fonts)), parameters(std::move(parameters)), resourceGeneration(resourceGeneration) {}
};
struct MarklinePlaybackFrame {
    MarklinePlaybackFrameView view{};
    std::vector<MarklineRect> clips, chrome;
    std::string activeBlock, text;
};
struct MarklineSelection { md::SelectionSnapshot snapshot; };
struct MarklineSearchResults { std::vector<md::SelectionSnapshot> matches; };
struct MarklinePaintList {
    std::atomic<size_t> references{1};
    std::unique_ptr<md::PortablePaintList> list;
};
struct MarklineStream {
    std::mutex mutex;
    std::shared_ptr<const md::PortableFontCollection> fonts;
    std::shared_ptr<const md::MLBuildParam> parameters;
    md::StreamRenderSession session;
    std::unique_ptr<md::StreamDocumentBuildContext> context;
};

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
bool validOptions(const MarklineOptions* options) {
    return options && std::isfinite(options->width) && options->width > 0 &&
        std::isfinite(options->font_size) && options->font_size > 0 &&
        std::isfinite(options->line_height_multiple) && options->line_height_multiple >= 0 &&
        (options->font_style & ~7) == 0;
}
bool validSource(const uint8_t* bytes, size_t length) {
    return (bytes || !length) && length <= md::ParserLimits{}.maxInputBytes;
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
    param->normalize();
    runtime = fonts->createLayoutRuntime(static_cast<int>(param->fontSize));
    auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
    builder->setParagraphLayoutRuntime(runtime);
    return builder;
}
MarklineStatus updateStream(MarklineStream* stream, const uint8_t* bytes, size_t length,
    md::StreamUpdateKind kind, MarklineStreamUpdate* update) {
    if (update) *update = {};
    if (!stream || !update || !validSource(bytes, length)) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        std::lock_guard<std::mutex> lock(stream->mutex);
        if (stream->session.closed()) return MARKLINE_CLOSED;
        if (kind == md::StreamUpdateKind::Append &&
            length > md::ParserLimits{}.maxInputBytes - stream->session.contentSize()) return MARKLINE_INVALID_ARGUMENT;
        md::PortablePlatformScope scope(stream->fonts);
        auto request = kind == md::StreamUpdateKind::Finish ? stream->session.finish() :
            (kind == md::StreamUpdateKind::Replace ? stream->session.replace(text(bytes, length)) : stream->session.append(text(bytes, length)));
        if (!request.valid()) return MARKLINE_CLOSED;
        md::StreamPreparedDocument prepared;
        auto result = stream->session.render(request, [&](const std::string& source, uint64_t revision) {
            prepared = stream->context->prepare(source, revision, stream->session);
            return prepared.document;
        });
        update->revision = result.revision();
        update->final_update = result.finalUpdate() ? 1 : 0;
        if (!result.published()) return MARKLINE_BUILD_FAILED;
        auto owned = std::unique_ptr<MarklineDocument>(new MarklineDocument(result.document(), stream->fonts, stream->parameters, prepared.resourceGeneration));
        stream->context->commit(prepared);
        update->document = owned.release();
        return MARKLINE_OK;
    });
}
} // namespace

extern "C" {
uint32_t markline_abi_version(void) { return 5; }
void markline_options_init(MarklineOptions* options) {
    if (options) *options = {320, 16, 0.35, nullptr, 0, 0, 0};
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
void markline_engine_release(MarklineEngine* engine) { delete engine; }
MarklineStatus markline_document_build(const MarklineEngine* engine, const MarklineOptions* options,
    const uint8_t* bytes, size_t length, MarklineDocument** document) {
    if (document) *document = nullptr;
    if (!engine || !document || !validOptions(options) || !validSource(bytes, length)) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        md::PortablePlatformScope scope(engine->fonts);
        std::shared_ptr<md::ParagraphLayoutRuntime> runtime;
        auto builder = builderFor(engine->fonts, *options, runtime);
        const auto resourceGeneration = md::ResourceSizeRegistry::shared().generation();
        auto built = builder->build(text(bytes, length));
        if (!built) return MARKLINE_BUILD_FAILED;
        *document = new MarklineDocument(std::move(built), engine->fonts, builder->buildParam(), resourceGeneration);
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
    if (rebuilt) *rebuilt = nullptr;
    if (!document || !rebuilt) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        md::PortablePlatformScope scope(document->fonts);
        auto builder = std::make_shared<md::RenderDocumentBuilder>(std::make_shared<md::MLBuildParam>(*document->parameters));
        builder->setParagraphLayoutRuntime(document->fonts->createLayoutRuntime(static_cast<int>(document->parameters->fontSize)));
        const auto resourceGeneration = md::ResourceSizeRegistry::shared().generation();
        const auto sourceEnd = document->document->getPresentationSourceEnd();
        auto result = builder->build(document->document->getSourceContent(), sourceEnd < 0 ? std::string::npos : static_cast<size_t>(sourceEnd));
        if (!result) return MARKLINE_BUILD_FAILED;
        *rebuilt = new MarklineDocument(std::move(result), document->fonts, document->parameters, resourceGeneration);
        return MARKLINE_OK;
    });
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
    if (stream) *stream = nullptr;
    if (!engine || !stream || !validOptions(options)) return MARKLINE_INVALID_ARGUMENT;
    return protect([&]() -> MarklineStatus {
        md::PortablePlatformScope scope(engine->fonts);
        std::shared_ptr<md::ParagraphLayoutRuntime> runtime;
        auto builder = builderFor(engine->fonts, *options, runtime);
        auto owned = std::unique_ptr<MarklineStream>(new MarklineStream());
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
MarklineStatus markline_stream_finish(MarklineStream* stream, MarklineStreamUpdate* update) {
    return updateStream(stream, nullptr, 0, md::StreamUpdateKind::Finish, update);
}
void markline_stream_release(MarklineStream* stream) { delete stream; }
} // extern C
