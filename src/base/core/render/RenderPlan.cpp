//
//  RenderPlan.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "RenderPlan.h"
#include "RenderTree.h"
#include "Color.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace md {

namespace {

bool finiteRect(const FrameRect& rect) {
    return std::isfinite(rect.x) && std::isfinite(rect.y) && std::isfinite(rect.width) && std::isfinite(rect.height) && rect.width >= 0.0 && rect.height >= 0.0;
}

bool hasValidGeometry(const FrameRenderCommand& command) {
    const FrameRenderPayload& payload = command.payload;
    if (!finiteRect(payload.rect) || !finiteRect(payload.visibleRect) || !std::isfinite(payload.baseline) ||
        !std::isfinite(payload.textData().fontSize) || !std::isfinite(payload.borderWidth) ||
        !std::isfinite(payload.glyphOffsetX) || !std::isfinite(payload.glyphOffsetY)) return false;
    return !payload.resourceSizing || payload.resourceSizing->placeholderSize.isValid();
}

bool hasValidGeometry(const BlockContainerPlacement& placement) {
    return finiteRect(placement.viewport) && finiteRect(placement.content) && std::isfinite(placement.pinnedLeadingWidth) && placement.pinnedLeadingWidth >= 0 &&
        std::isfinite(placement.headerHeight) && placement.headerHeight >= 0;
}

bool sameRect(const FrameRect& a, const FrameRect& b) {
    return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
}

FrameRect united(const FrameRect& a, const FrameRect& b) {
    if (a.width <= 0.0 || a.height <= 0.0) return b;
    if (b.width <= 0.0 || b.height <= 0.0) return a;
    const double x = std::min(a.x, b.x), y = std::min(a.y, b.y);
    return {x, y, std::max(a.x + a.width, b.x + b.width) - x, std::max(a.y + a.height, b.y + b.height) - y};
}

bool sameGlyphs(const std::shared_ptr<const GlyphRunPaintContract>& a, const std::shared_ptr<const GlyphRunPaintContract>& b) {
    if (a == b) return true;
    if (!a || !b || a->textPaint.fontName != b->textPaint.fontName || a->textPaint.fontStyle != b->textPaint.fontStyle || a->textPaint.fontSize != b->textPaint.fontSize ||
        a->originX != b->originX || a->baselineY != b->baselineY || a->hasResolvedGlyphIds != b->hasResolvedGlyphIds ||
        a->direction != b->direction || a->textPaint.text != b->textPaint.text || a->glyphs.size() != b->glyphs.size()) return false;
    for (size_t index = 0; index < a->glyphs.size(); ++index) {
        const GlyphPaintSpan& x = a->glyphs[index];
        const GlyphPaintSpan& y = b->glyphs[index];
        if (x.glyphId != y.glyphId || x.x != y.x || x.y != y.y || x.xAdvance != y.xAdvance) return false;
    }
    return true;
}

bool sameColor(const std::shared_ptr<Color>& left, const std::shared_ptr<Color>& right) {
    return left == right || (left && right && left->equals(*right));
}

bool samePaint(const FrameRenderCommand& left, const FrameRenderCommand& right) {
    const FrameRenderPayload& a = left.payload;
    const FrameRenderPayload& b = right.payload;
    if (left.type != right.type || left.frameType != right.frameType || !sameRect(a.rect, b.rect) || !sameRect(a.visibleRect, b.visibleRect) ||
        a.independentSourceRegion != b.independentSourceRegion || a.baseline != b.baseline || a.textData().text != b.textData().text || a.semantic != b.semantic || a.codeTokenKind != b.codeTokenKind || a.textData().fontName != b.textData().fontName || a.textData().fontSize != b.textData().fontSize ||
        a.textData().fontStyle != b.textData().fontStyle || a.inlineCodePaddingResolved != b.inlineCodePaddingResolved || a.inlineCodeLeadingPadding != b.inlineCodeLeadingPadding ||
        a.inlineCodeTrailingPadding != b.inlineCodeTrailingPadding || a.foregroundRGBA != b.foregroundRGBA || a.hasForegroundColor != b.hasForegroundColor ||
        a.backgroundRGBA != b.backgroundRGBA || a.hasBackgroundColor != b.hasBackgroundColor || !sameColor(a.foregroundColor, b.foregroundColor) ||
        !sameColor(a.backgroundColor, b.backgroundColor) || a.clippedByViewport != b.clippedByViewport || a.borderWidth != b.borderWidth ||
        a.hasTablePaintPayload != b.hasTablePaintPayload || a.tableBackgroundRGBA != b.tableBackgroundRGBA || a.tableBorderRGBA != b.tableBorderRGBA ||
        !sameColor(a.tableBorderColor, b.tableBorderColor) || a.textData().stableFontId != b.textData().stableFontId || a.textData().glyphSchemaVersion != b.textData().glyphSchemaVersion ||
        a.textData().fontGeneration != b.textData().fontGeneration || a.textData().providerRolloverGeneration != b.textData().providerRolloverGeneration || a.textData().providerRolloverSequence != b.textData().providerRolloverSequence ||
        a.textData().containsColorGlyphs != b.textData().containsColorGlyphs || a.glyphOffsetX != b.glyphOffsetX || a.glyphOffsetY != b.glyphOffsetY || a.platformView != b.platformView || a.textData().textRuns.size() != b.textData().textRuns.size() ||
        !sameGlyphs(a.retainedGlyphRun, b.retainedGlyphRun)) return false;
    for (size_t index = 0; index < a.textData().textRuns.size(); ++index) {
        const FrameRenderTextRun& x = a.textData().textRuns[index];
        const FrameRenderTextRun& y = b.textData().textRuns[index];
        if (x.startByte != y.startByte || x.endByte != y.endByte || x.codeTokenKind != y.codeTokenKind || x.foregroundRGBA != y.foregroundRGBA ||
            x.hasForegroundColor != y.hasForegroundColor || x.backgroundRGBA != y.backgroundRGBA || x.hasBackgroundColor != y.hasBackgroundColor) return false;
    }
    return true;
}

}

FrameRect FrameRenderCommand::paintBounds() const {
    if (type == FrameRenderCommandType::Skip || type == FrameRenderCommandType::DrawTable) return {};
    if (type == FrameRenderCommandType::DrawContainer && !payload.hasBackgroundColor && !payload.backgroundColor &&
        frameType != FrameTypeCode && payload.semantic != RenderSemantic::InlineCodeBackground) return {};
    FrameRect bounds = united(payload.rect, payload.visibleRect);
    if (type == FrameRenderCommandType::DrawText && payload.hasTextPayload()) {
        // Include overhangs and diacritics outside the logical advance box.
        const double padding = (payload.textData().fontSize > 0.0 ? payload.textData().fontSize : 14.0) * 2.0;
        bounds = {bounds.x - padding, bounds.y - padding, bounds.width + padding * 2.0, bounds.height + padding * 2.0};
    }
    return bounds;
}

bool RenderPlan::compatiblePaintInputs(const RenderPlan& previous) const {
    return layoutWidth == previous.layoutWidth && fontName == previous.fontName && fontSize == previous.fontSize &&
        publicationReceipt.providerRolloverGeneration == previous.publicationReceipt.providerRolloverGeneration &&
        publicationReceipt.providerRolloverSequence == previous.publicationReceipt.providerRolloverSequence;
}

size_t RenderPlan::sharedCommandPrefix(const RenderPlan& previous) const {
    if (!compatiblePaintInputs(previous)) return 0;
    const auto size = std::min(commands.size(), previous.commands.size());
    size_t first = 0;
    while (first < size) {
        const auto count = commands.sharedRunLength(previous.commands, first, first, size - first);
        if (!count) break;
        first += count;
    }
    return first;
}

bool RenderPlan::matchesRecording(size_t first, size_t count, const RenderPlan& prior, size_t priorFirst) const {
    if (!count || count > recordingLimit() || first > commands.size() || count > commands.size() - first ||
        priorFirst > prior.commands.size() || count > prior.commands.size() - priorFirst ||
        !compatiblePaintInputs(prior)) return false;
    for (size_t i = 0; i < count; ++i) {
        const auto shared = commands.sharedRunLength(prior.commands, first + i, priorFirst + i, count - i);
        if (shared) { i += shared - 1; continue; }
        const auto& next = commands.publishedAt(first + i);
        const auto& old = prior.commands.publishedAt(priorFirst + i);
        if (samePaint(next, old)) continue;
        // Structural commands may grow without changing any pixels.
        const auto a = next.paintBounds(), b = old.paintBounds();
        if (a.width || a.height || b.width || b.height) return false;
    }
    return true;
}

std::shared_ptr<const RenderPlan> RenderPlan::recordingSlice(size_t first, size_t count,
        const std::shared_ptr<const RenderPlan>& prior) const {
    if (!count || count > recordingLimit() || first > commands.size() || count > commands.size() - first) return {};
    const auto page = first / recordingLimit();
    const bool full = count == recordingLimit() && first % recordingLimit() == 0 &&
        commands.pages_ && page < commands.pages_->full.size();
    if (prior && prior->commands.size() == count && matchesRecording(first, count, *prior, 0)) return prior;
    auto result = std::make_shared<RenderPlan>();
    result->layoutWidth = layoutWidth;
    result->fontName = fontName;
    result->fontSize = fontSize;
    result->usesRenderTree = usesRenderTree;
    result->documentGeneration = documentGeneration;
    result->publicationReceipt = publicationReceipt;
    result->publicationOutcome = publicationOutcome;
    if (full) {
        result->commands.startPages(count);
        result->commands.pages_->full.push_back(commands.pages_->full[page]);
    } else if (commands.pages_ && !commands.pages_->selected.empty()) {
        // Locate the page containing the first selected command, then keep
        // exactly the pages intersecting this slice (also for nested slices).
        auto selection = std::make_shared<RenderCommandBuffer::Pages>();
        const auto& spans = commands.pages_->spans;
        auto span = std::upper_bound(spans.begin(), spans.end(), first,
            [](size_t offset, const auto& entry) { return offset < entry.first; });
        --span;
        selection->spans.push_back({0, span->owner});
        while (++span != spans.end() && span->first < first + count)
            selection->spans.push_back({span->first - first, span->owner});
        const auto begin = commands.pages_->selected.begin() + first;
        selection->selected.assign(begin, begin + count);
        result->commands.pages_ = std::move(selection);
    } else {
        result->commands.reserve(count);
        for (size_t i = 0; i < count; ++i) result->commands.push_back(commands.publishedAt(first + i));
    }
    return result;
}

bool RenderPlan::canReusePaint(const RenderPlan& previous) const {
    if (commands.size() != previous.commands.size() || !compatiblePaintInputs(previous) ||
        !validationForPaint().ready() || !previous.validationForPaint().ready()) return false;
    for (size_t i = 0; i < commands.size(); ++i) {
        const auto& x = commands.publishedAt(i);
        const auto& y = previous.commands.publishedAt(i);
        if (x.type != y.type || x.payload.platformView || y.payload.platformView ||
            x.payload.resourceSizing || y.payload.resourceSizing ||
            x.type == FrameRenderCommandType::DrawCustomView) return false;
    }
    const auto damage = damageFrom(previous);
    return damage.width == 0 && damage.height == 0;
}

FrameRect RenderPlan::damageFrom(const RenderPlan& previous) const {
    FrameRect damage;
    const bool sameEnvironment = compatiblePaintInputs(previous);
    if (sameEnvironment && commands.sharesStorage(previous.commands)) return {};
    const size_t count = std::max(commands.size(), previous.commands.size());
    for (size_t index = 0; index < count; ++index) {
        if (sameEnvironment) {
            const size_t shared = commands.sharedRunLength(previous.commands, index, index, count - index);
            if (shared) { index += shared - 1; continue; }
        }
        if (sameEnvironment && index < commands.size() && index < previous.commands.size() && samePaint(commands.publishedAt(index), previous.commands.publishedAt(index))) continue;
        if (index < commands.size()) damage = united(damage, commands.publishedAt(index).paintBounds());
        if (index < previous.commands.size()) damage = united(damage, previous.commands.publishedAt(index).paintBounds());
    }
    return damage;
}

FrameRenderCommandType RenderCommandFactory::typeFor(const FrameRenderItem& item) {
    switch (item.type) {
        case FrameTypeText:
        case FrameTypeInline:
            if (item.textData().text.empty()) return FrameRenderCommandType::DrawContainer;
            return FrameRenderCommandType::DrawText;
        case FrameTypeRule:
            return FrameRenderCommandType::DrawRule;
        case FrameTypeCustomView:
            return FrameRenderCommandType::DrawCustomView;
        case FrameTypeTable:
            return FrameRenderCommandType::DrawTable;
        case FrameTypeTableCell:
            return FrameRenderCommandType::DrawTableCell;
        case FrameTypeHorizontal:
        case FrameTypeVertical:
        case FrameTypeList:
        case FrameTypeQuote:
        case FrameTypeScale:
        case FrameTypeCode:
        case FrameTypeParagraph:
        case FrameTypeLine:
            return FrameRenderCommandType::DrawContainer;
        case FrameTypeGlue:
        case FrameTypeStrut:
        case FrameTypeUnknown:
        default:
            return FrameRenderCommandType::Skip;
    }
}

bool FrameRenderPayload::hasTextPayload() const {
    return !textData().text.empty();
}

bool FrameRenderPayload::hasResourcePayload() const {
    return resourceSizing && resourceSizing->placeholderSize.isValid();
}

RenderPlanValidationResult RenderPlan::validate() const {
    if (!usesRenderTree) return {RenderPlanValidationStatus::MissingRenderTree, "render-tree-missing"};
    // A validated empty plan is a no-op paint that can unmount previous native views.
    if (requiresFallback) return {RenderPlanValidationStatus::FallbackRequired, "fallback-required"};
    if (publicationOutcome != TextPublicationOutcome::Committed) return {RenderPlanValidationStatus::PublicationNotCommitted, "publication-not-committed"};
    if (publicationReceipt.outcome != publicationOutcome) return {RenderPlanValidationStatus::PublicationReceiptMismatch, "publication-receipt-mismatch"};
    if (publicationReceipt.hasProvenance() && documentGeneration == 0) return {RenderPlanValidationStatus::MissingDocumentGeneration, "document-generation-missing"};
    if (publicationReceipt.documentGeneration != documentGeneration) {
        return {RenderPlanValidationStatus::PublicationReceiptMismatch, "publication-receipt-mismatch"};
    }
    for (size_t i = 0; i < commands.size(); ++i)
        if (!hasValidGeometry(commands.publishedAt(i))) return {RenderPlanValidationStatus::InvalidGeometry, "render-geometry-invalid"};
    if (!std::isfinite(layoutWidth) || layoutWidth < 0.0 || !std::isfinite(fontSize) || fontSize <= 0.0 ||
        !std::all_of(blockContainerPlacements.begin(), blockContainerPlacements.end(), [](const BlockContainerPlacement& placement) { return hasValidGeometry(placement); })) {
        return {RenderPlanValidationStatus::InvalidGeometry, "render-geometry-invalid"};
    }
    return {RenderPlanValidationStatus::Ready, "ready"};
}

// Built before publication, then read without mutation by drawing threads. The
// cache is shared only with plans that retain exactly the same immutable commands.
struct RenderPlan::PaintIndex {
    struct Node { FrameRect bounds; size_t begin = 0, end = 0, left = 0, right = 0; bool native = false; };
    RenderPlanValidationResult validation;
    RenderPlanGlyphSummary glyphSummary;
    std::vector<Node> nodes;
};

void RenderPlan::reuseFrozenPaint(const RenderPlan& previous) {
    // Called only by the split builder after verifying host geometry and
    // sharing the exact frozen storage. No snapshot or parent plan is retained.
    if (previous.paintCache_.index &&
        commands.sharesStorage(previous.commands)) {
        paintCache_.index = previous.paintCache_.index;
    }
}

void RenderPlan::prepareForPainting(const RenderPlanValidationResult& validation) const {
    if (!validation.ready()) {
        paintCache_.index.reset();
        return;
    }
    if (paintCache_.index) return;
    auto index = std::make_shared<PaintIndex>();
    index->validation = validation;
    index->glyphSummary = retainedGlyphSummary();
    // Midpoint splitting produces at most a complete tree of this depth.
    size_t leafCount = 1;
    while (leafCount < (commands.size() + 7) / 8) leafCount *= 2;
    index->nodes.reserve(commands.empty() ? 0 : leafCount * 2 - 1);
    const auto build = [&](const auto& self, size_t begin, size_t end) -> size_t {
        const size_t slot = index->nodes.size();
        index->nodes.push_back({});
        PaintIndex::Node node;
        node.begin = begin; node.end = end;
        if (end - begin <= 8) {
            for (size_t i = begin; i < end; ++i) {
                node.bounds = united(node.bounds, commands.publishedAt(i).paintBounds());
                node.native = node.native || commands.publishedAt(i).type == FrameRenderCommandType::DrawCustomView;
            }
        } else {
            const size_t middle = begin + (end - begin) / 2;
            node.left = self(self, begin, middle); node.right = self(self, middle, end);
            node.bounds = united(index->nodes[node.left].bounds, index->nodes[node.right].bounds);
            node.native = index->nodes[node.left].native || index->nodes[node.right].native;
        }
        index->nodes[slot] = node;
        return slot;
    };
    if (!commands.empty()) build(build, 0, commands.size());
    paintCache_.index = std::move(index);
}

RenderPlanValidationResult RenderPlan::validationForPaint() const {
    return paintCache_.index ? paintCache_.index->validation : validate();
}

bool RenderPlan::indexedPaintBounds(FrameRect& bounds) const {
    const auto& index = paintCache_.index;
    if (!index || index->nodes.empty() || index->nodes.front().native) return false;
    bounds = index->nodes.front().bounds;
    return bounds.width > 0 && bounds.height > 0;
}

size_t RenderPlan::visitVisibleCommands(const FrameRect& clip, const std::function<void(const FrameRenderCommand&)>& visitor) const {
    const auto intersects = [&](const FrameRect& rect) {
        return clip.width > 0 && clip.height > 0 && rect.width > 0 && rect.height > 0 &&
            rect.x < clip.x + clip.width && clip.x < rect.x + rect.width &&
            rect.y < clip.y + clip.height && clip.y < rect.y + rect.height;
    };
    size_t visited = 0;
    if (!paintCache_.index) {
        // A contiguous iterator would materialize a copy of a frozen selection.
        for (size_t i = 0; i < commands.size(); ++i) {
            const auto& command = commands.publishedAt(i);
            if (command.type == FrameRenderCommandType::DrawCustomView || intersects(command.paintBounds())) {
                visitor(command);
                ++visited;
            }
        }
        return visited;
    }
    const auto visit = [&](const auto& self, size_t slot) -> void {
        const auto& node = paintCache_.index->nodes[slot];
        if (!node.native && !intersects(node.bounds)) return;
        if (node.end - node.begin <= 8) {
            for (size_t i = node.begin; i < node.end; ++i) {
                const auto& command = commands.publishedAt(i);
                if (command.type == FrameRenderCommandType::DrawCustomView || intersects(command.paintBounds())) { visitor(command); ++visited; }
            }
            return;
        }
        self(self, node.left); self(self, node.right);
    };
    if (!paintCache_.index->nodes.empty()) visit(visit, 0);
    return visited;
}

bool RenderPlan::empty() const {
    return commands.empty();
}

size_t RenderPlan::commandCount() const {
    return commands.size();
}

RenderPlanGlyphSummary RenderPlan::retainedGlyphSummary() const {
    if (paintCache_.index) return paintCache_.index->glyphSummary;
    RenderPlanGlyphSummary summary;
    for (size_t i = 0; i < commands.size(); ++i) {
        const auto& command = commands.publishedAt(i);
        if (!command.payload.hasRetainedGlyphPayload()) continue;
        if (summary.fontGeneration == 0) {
            summary.fontGeneration = command.payload.textData().fontGeneration;
            summary.providerRolloverGeneration = command.payload.textData().providerRolloverGeneration;
            summary.providerRolloverSequence = command.payload.textData().providerRolloverSequence;
        }
        ++summary.commandCount;
        summary.glyphCount += command.payload.retainedGlyphRun->glyphs.size();
    }
    return summary;
}

bool RenderPlanViewportResult::ready() const {
    return decision == RenderPlanViewportDecision::Ready;
}

RenderPlanViewportResult RenderPlan::viewportResult(double viewportWidth, double tolerance) const {
    RenderPlanViewportResult result;
    result.layoutWidth = layoutWidth;
    result.viewportWidth = viewportWidth;
    if (!std::isfinite(layoutWidth) || !std::isfinite(viewportWidth) ||
        !std::isfinite(tolerance) || layoutWidth <= 0.0 ||
        viewportWidth <= 0.0 || tolerance < 0.0) {
        result.machineReason = "layout-width-invalid";
        return result;
    }
    if (std::abs(layoutWidth - viewportWidth) > tolerance) {
        result.decision = RenderPlanViewportDecision::RelayoutRequired;
        result.machineReason = "layout-width-superseded";
        return result;
    }
    result.decision = RenderPlanViewportDecision::Ready;
    result.machineReason = "layout-width-current";
    return result;
}

bool FrameRenderPayload::hasRetainedGlyphPayload() const {
    return textData().glyphSchemaVersion == kGlyphPaintSchemaVersion && retainedGlyphRun && !retainedGlyphRun->empty() && textData().fontGeneration > 0;
}

bool FrameRenderCommand::canRenderDirectly() const {
    switch (type) {
        case FrameRenderCommandType::DrawRule:
            return true;
        case FrameRenderCommandType::DrawCustomView:
            return payload.platformView || payload.hasResourcePayload();
        case FrameRenderCommandType::DrawText:
            return payload.hasTextPayload();
        case FrameRenderCommandType::DrawTable:
            return true;
        case FrameRenderCommandType::DrawContainer:
        case FrameRenderCommandType::Skip:
            return false;
        case FrameRenderCommandType::DrawTableCell:
            return payload.hasTablePaintPayload;
    }
    return false;
}


std::string RenderCommandFactory::resourceId(const FrameRenderItem& item) {
    if (!item.interactionData().imageResourceId.empty()) return item.interactionData().imageResourceId;
    if (!item.interactionData().url.empty()) return item.interactionData().url;
    std::string id;
    id.reserve(72);
    id.append("frame:").append(std::to_string(item.id));
    if (item.sourceRange.isValid()) {
        id.append(":").append(std::to_string(item.sourceRange.start)).append(":").append(std::to_string(item.sourceRange.end));
    }
    return id;
}

ResourceSizingRequest RenderCommandFactory::resourceSizing(const FrameRenderItem& item) {
    ResourceSizingRequest request;
    request.resourceId = resourceId(item);
    request.kind = !item.interactionData().imageResourceId.empty() || item.role == HitRegionRoleImage ? ResourceSizingKind::Image : ResourceSizingKind::CustomView;
    request.placeholderSize.width = item.rect.width;
    request.placeholderSize.height = item.rect.height;
    request.placeholderSize.depth = 0.0;
    request.sourceRange = item.sourceRange;
    request.url = item.interactionData().imageResourceId.empty() ? item.interactionData().url : item.interactionData().imageResourceId;
    return request;
}

FrameRenderPayload RenderCommandFactory::payloadFor(const FrameRenderItem& item) {
    FrameRenderPayload payload;
    payload.rect = item.rect;
    payload.visibleRect = item.rect;
    payload.baseline = item.baseline;
    payload.shareTextData(item);
    payload.independentSourceRegion = bool(item.markdownRegion);
#if defined(DEBUG) && DEBUG
    payload.styleToken = item.styleToken;
#endif
    payload.semantic = item.semantic;
    payload.codeTokenKind = item.codeTokenKind;
    payload.inlineCodePaddingResolved = item.inlineCodePaddingResolved;
    payload.inlineCodeLeadingPadding = item.inlineCodeLeadingPadding;
    payload.inlineCodeTrailingPadding = item.inlineCodeTrailingPadding;
    payload.foregroundRGBA = item.foregroundRGBA;
    payload.hasForegroundColor = item.hasForegroundColor;
    payload.backgroundRGBA = item.backgroundRGBA;
    payload.hasBackgroundColor = item.hasBackgroundColor;
    payload.foregroundColor = item.foregroundColor;
    payload.backgroundColor = item.backgroundColor;
    payload.platformView = item.platformView;
    payload.retainedGlyphRun = item.retainedGlyphRun;
    if (item.type == FrameTypeCustomView || item.role == HitRegionRoleImage) {
        payload.resourceSizing = std::make_shared<const ResourceSizingRequest>(resourceSizing(item));
    }
    if (item.type == FrameTypeTableCell) {
        payload.borderWidth = item.borderWidth > 0.0 ? item.borderWidth : 1.0;
        payload.hasTablePaintPayload = true;
        payload.tableBackgroundRGBA = item.hasBackgroundColor ? item.backgroundRGBA : (item.semantic == RenderSemantic::TableHeader ? 0xfff3f4f6 : 0xffffffff);
        payload.tableBorderRGBA = 0xffd0d7de;
        payload.tableBorderColor = item.borderColor;
    }
    return payload;
}

FrameRenderCommand RenderCommandFactory::commandForHost(const FrameRenderItem& item) {
    FrameRenderCommand command;
    command.type = typeFor(item);
    command.frameType = item.type;
    command.fragmentId = item.id;
    command.payload = payloadFor(item);
    return command;
}

FrameRenderCommand RenderCommandFactory::commandFor(const FrameRenderItem& item) {
    auto command = commandForHost(item);
    command.blockContainerId = item.blockContainerId();
    return command;
}

namespace {
bool needsFallback(const FrameRenderCommand& command, bool direct) {
    if (command.type == FrameRenderCommandType::Skip)
        return command.frameType != FrameTypeGlue && command.frameType != FrameTypeStrut;
    return !direct && command.type != FrameRenderCommandType::DrawContainer;
}
}

bool FrameRenderCommand::validForPublication() const {
    return hasValidGeometry(*this) && !needsFallback(*this, canRenderDirectly());
}

RenderPlan RenderPlanBuilder::build(const RenderTree& tree, const RenderPlan* previous) {
    RenderPlan plan = metadata(tree);
    if (!plan.sourceRenderSnapshot) return plan;
    const auto& items = plan.sourceRenderSnapshot->fragments();
    constexpr size_t page = RenderCommandBuffer::pageSize;
    const bool segmented = previous && previous->sourceRenderSnapshot && plan.blockContainerPlacements.empty() &&
        items.size() >= RenderCommandBuffer::pagingThreshold;
    const size_t sharedItems = segmented && previous->commands.pages_
        ? items.sharedPrefix(previous->sourceRenderSnapshot->fragments(), [](const auto&) { return true; }) : 0;
    if (segmented) plan.commands.startPages(items.size());
    else plan.commands.reserve(items.size());
    for (size_t i = 0; i < items.size(); ++i) {
        if (segmented && i % page == 0 && items.size() - i >= page && previous->commands.pages_ &&
            previous->sourceRenderSnapshot->fragments().size() >= i + page) {
            const auto& before = previous->sourceRenderSnapshot->fragments();
            size_t count = (i + page <= sharedItems || items.sharesIndexPage(before, i, page)) ? page : 0;
            while (count < page && &items[i + count] == &before[i + count]) ++count;
            if (count == page && plan.commands.sharePage(previous->commands, i)) {
                for (size_t j = i; j < i + page; ++j) {
                    const auto& command = previous->commands.publishedAt(j);
                    const bool direct = command.canRenderDirectly();
                    if (direct) ++plan.directCommandCount;
                    if (needsFallback(command, direct)) plan.requiresFallback = true;
                }
                i += page - 1;
                continue;
            }
        }
        auto command = RenderCommandFactory::commandFor(items[i]);
        const bool direct = command.canRenderDirectly();
        if (direct) ++plan.directCommandCount;
        if (needsFallback(command, direct)) plan.requiresFallback = true;
        plan.commands.appendPublished(std::move(command));
    }
    return plan;
}

RenderPlan RenderPlanBuilder::metadata(const RenderTree& tree) {
    const auto& snapshot = tree.renderSnapshot();
    RenderPlan plan;
    if (!snapshot) return plan;
    plan.usesRenderTree = true;
    plan.blockContainerPlacements = snapshot->blockContainerPlacements();
    plan.layoutWidth = snapshot->layoutWidth();
    plan.documentGeneration = snapshot->documentGeneration();
    plan.publicationOutcome = snapshot->publicationOutcome();
    plan.publicationReceipt = snapshot->publicationReceipt();
    plan.sourceRenderSnapshot = snapshot;
    return plan;
}

}
