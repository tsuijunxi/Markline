//
//  RenderDocument.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "RenderDocument.h"
#include "AccessibilitySnapshot.h"
#include "RenderTree.h"
#include "RenderNode.h"
#include "RenderPlan.h"
#include "BlockContainerMountSpec.h"

#include "DiagnosticTimer.h"
#include "GlyphRunPaint.h"
#include "TextGeometry.h"

#include <algorithm>
#include <utility>

namespace md {

namespace {
bool samePlaybackRect(const FrameRect& a, const FrameRect& b) {
    return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
}

bool samePlaybackRun(const std::shared_ptr<const GlyphRunPaintContract>& a, const std::shared_ptr<const GlyphRunPaintContract>& b) {
    if (a == b) return true;
    if (!a || !b || a->direction != b->direction || a->textPaint.text != b->textPaint.text ||
        a->glyphs.size() != b->glyphs.size() || a->clusters.size() != b->clusters.size()) return false;
    for (size_t i = 0; i < a->glyphs.size(); ++i) {
        const auto& x = a->glyphs[i]; const auto& y = b->glyphs[i];
        if (x.x != y.x || x.xAdvance != y.xAdvance) return false;
    }
    for (size_t i = 0; i < a->clusters.size(); ++i) {
        const auto& x = a->clusters[i]; const auto& y = b->clusters[i];
        if (x.utf8Start != y.utf8Start || x.utf8End != y.utf8End || x.glyphStart != y.glyphStart || x.glyphEnd != y.glyphEnd ||
            x.sourceRange.start != y.sourceRange.start || x.sourceRange.end != y.sourceRange.end) return false;
    }
    return true;
}

// Source stability alone cannot validate custom measurement or a reprojected
// table. Compare the inputs actually consumed by playback, without allocating
// text units. Parent/id checks preserve structural boundaries and dedup scopes.
bool samePlaybackPrefix(const RenderSnapshot& a, const RenderSnapshot& b, double bottom) {
    const auto relevant = [bottom](const FrameRenderItem& item) {
        return item.rect.y < bottom && (textgeometry::isSelectable(item) || item.type == FrameTypeTableCell ||
            (item.type == FrameTypeCustomView && !item.isContainerChrome) ||
            item.semantic == RenderSemantic::HorizontalRule || item.semantic == RenderSemantic::CodeBlock ||
            item.semantic == RenderSemantic::ListMarker || item.semantic == RenderSemantic::QuoteRule || item.semantic == RenderSemantic::CodeLineNumber);
    };
    auto left = a.fragments().begin(), right = b.fragments().begin();
    for (;;) {
        while (left != a.fragments().end() && !relevant(*left)) ++left;
        while (right != b.fragments().end() && !relevant(*right)) ++right;
        if (left == a.fragments().end() || right == b.fragments().end())
            return left == a.fragments().end() && right == b.fragments().end();
        const auto& x = *left++; const auto& y = *right++;
        if (x.rect.y + x.rect.height > bottom || y.rect.y + y.rect.height > bottom || !samePlaybackRect(x.rect, y.rect) ||
            x.id != y.id || x.parentId != y.parentId || x.type != y.type || x.semantic != y.semantic ||
            x.isContainerChrome != y.isContainerChrome || x.sourceRange.start != y.sourceRange.start || x.sourceRange.end != y.sourceRange.end ||
            x.markdownRegion != y.markdownRegion || x.blockContainerId != y.blockContainerId || x.accessibilityLabel != y.accessibilityLabel ||
            x.textData().text != y.textData().text || x.decodedTextOffset != y.decodedTextOffset || x.baseline != y.baseline ||
            x.lineIndex != y.lineIndex || x.paintOrder != y.paintOrder || !samePlaybackRun(x.retainedGlyphRun, y.retainedGlyphRun)) return false;
    }
}

std::shared_ptr<const std::string> emptyDocumentText() {
    static const auto empty = std::make_shared<const std::string>();
    return empty;
}
}

RenderDocument::PublishedRenderDocument::PublishedRenderDocument(std::shared_ptr<const RenderTree> nextTree,
    std::shared_ptr<const RenderPlan> nextPlan, std::shared_ptr<const BlockContainerRenderPlanSplit> containers,
    std::shared_ptr<const std::string> raw, std::shared_ptr<const std::string> source, size_t sourceEnd)
    : rawStorage_(raw ? std::move(raw) : emptyDocumentText()), sourceStorage_(source ? std::move(source) : emptyDocumentText()),
      tree(std::move(nextTree)), plan(std::move(nextPlan)), blockContainers(std::move(containers)),
      rawContent(*rawStorage_), sourceContent(*sourceStorage_), presentationSourceEnd(sourceEnd) {}

bool RenderDocument::directPlanGeometry(const std::shared_ptr<const RenderPlan>& plan, double& width, double& height) {
    if (!plan || !plan->validate().ready()) return false;
    width = 0.0;
    height = 0.0;
    for (const FrameRenderCommand& command : plan->commands) {
        const FrameRect& rect = command.payload.visibleRect;
        if (rect.width <= 0.0 || rect.height <= 0.0) continue;
        width = std::max(width, rect.x + rect.width);
        height = std::max(height, rect.y + rect.height);
    }
    return width > 0.0 && height > 0.0;
}

bool RenderDocument::renderTreeGeometry(const std::shared_ptr<const RenderTree>& tree, double& width, double& height) {
    const std::shared_ptr<const RenderNode>& root = tree ? tree->layoutRoot() : nullptr;
    if (!root) return false;
    width = root->rect().width;
    height = root->rect().height;
    return width > 0.0 || height > 0.0;
}

int RenderDocument::getDocumentHeight() const {
    const auto document = publicationSnapshot();
    if (!document) return 0;
    double width = 0.0;
    double height = 0.0;
    if (renderTreeGeometry(document->tree, width, height) || directPlanGeometry(document->plan, width, height)) {
        return static_cast<int>(height + 0.99);
    }
    return 0;
}

int RenderDocument::getDocumentWidth() const {
    const auto document = publicationSnapshot();
    if (!document) return 0;
    double width = 0.0;
    double height = 0.0;
    if (renderTreeGeometry(document->tree, width, height) || directPlanGeometry(document->plan, width, height)) {
        return static_cast<int>(width + 0.99);
    }
    return 0;
}

std::shared_ptr<const RenderDocument::PublishedRenderDocument> RenderDocument::publicationSnapshot() const {
    std::lock_guard<std::mutex> lock(publicationMutex);
    return publishedDocument;
}

std::shared_ptr<RenderDocument> RenderDocument::withPendingSource(const std::string& source, size_t presentationSourceEnd) const {
    const auto publication = publicationSnapshot();
    if (!publication || publication->presentationSourceEnd == std::string::npos || publication->presentationSourceEnd != presentationSourceEnd ||
        presentationSourceEnd >= source.size() || publication->sourceContent.size() < presentationSourceEnd ||
        source.compare(0, presentationSourceEnd, publication->sourceContent, 0, presentationSourceEnd) != 0) return {};
    auto document = std::make_shared<RenderDocument>();
    document->publishedDocument = std::make_shared<const PublishedRenderDocument>(PublishedRenderDocument{publication->tree, publication->plan, publication->blockContainers, publication->rawStorage_, std::make_shared<const std::string>(source), presentationSourceEnd});
    document->pendingRawContent_ = document->publishedDocument->rawStorage_;
    document->pendingSourceContent_ = document->publishedDocument->sourceStorage_;
    document->pendingPresentationSourceEnd_ = presentationSourceEnd;
    // Only source hidden behind the same presentation boundary changed. The
    // snapshot (including source mapping and viewports) is exactly identical.
    // Share immutable playback storage; never retain the previous document.
    if (publication->tree) {
        std::lock_guard<std::mutex> lock(playbackMutex_);
        if (playbackPlan_ && playbackSnapshot_.lock() == publication->tree->renderSnapshot()) {
            document->playbackSnapshot_ = playbackSnapshot_;
            document->playbackPlan_ = playbackPlan_;
        }
    }
    return document;
}

std::shared_ptr<const SelectionResolver> RenderDocument::selectionResolverFor(const std::shared_ptr<const PublishedRenderDocument>& publication) const {
    if (!publication || !publication->tree || !publication->tree->renderSnapshot()) return {};
    std::lock_guard<std::mutex> lock(selectionGeometryMutex_);
    if (selectionPublication_.lock() != publication) {
        const auto& source = publication->sourceContent.empty() ? publication->rawContent : publication->sourceContent;
        selectionResolver_ = std::make_shared<const SelectionResolver>(*publication->tree->renderSnapshot(), source);
        selectionPublication_ = publication;
    }
    return selectionResolver_;
}

std::shared_ptr<const RenderTree> RenderDocument::getRenderTree() const {
    const auto document = publicationSnapshot();
    return document ? document->tree : nullptr;
}
bool RenderDocument::commitRenderDocument(const std::shared_ptr<const RenderPlan>& plan, const std::shared_ptr<const RenderTree>& tree, RenderBuildMetrics* metrics, std::string* rejectionReason) {
#if !defined(DEBUG) || !DEBUG
    metrics = nullptr;
#endif
    const DiagnosticTimer freezeTimer;
    const auto frozen = plan ? std::make_shared<const RenderPlan>(*plan) : nullptr;
#if defined(DEBUG) && DEBUG
    if (metrics) {
        metrics->planFreezeNanoseconds = freezeTimer.elapsedNanoseconds();
        metrics->copiedCommandCount = frozen ? frozen->commands.size() : 0;
    }
#endif
    return publishRenderDocument(frozen, tree, metrics, rejectionReason);
}

bool RenderDocument::commitRenderDocument(RenderPlan&& plan, const std::shared_ptr<const RenderTree>& tree, RenderBuildMetrics* metrics, std::string* rejectionReason) {
#if !defined(DEBUG) || !DEBUG
    metrics = nullptr;
#endif
    const DiagnosticTimer freezeTimer;
    const auto frozen = std::make_shared<const RenderPlan>(std::move(plan));
#if defined(DEBUG) && DEBUG
    if (metrics) {
        metrics->planFreezeNanoseconds = freezeTimer.elapsedNanoseconds();
        metrics->copiedCommandCount = 0;
    }
#endif
    return publishRenderDocument(frozen, tree, metrics, rejectionReason);
}

bool RenderDocument::publishRenderDocument(const std::shared_ptr<const RenderPlan>& publishedPlan, const std::shared_ptr<const RenderTree>& tree, RenderBuildMetrics* metrics, std::string* rejectionReason) {
#if !defined(DEBUG) || !DEBUG
    metrics = nullptr;
#endif
    if (rejectionReason) rejectionReason->clear();
    const auto reject = [&](const std::string& reason) {
        if (rejectionReason) *rejectionReason = reason;
        return false;
    };
    if (!publishedPlan) return reject("render-plan-missing");
    const DiagnosticTimer validationTimer;
    const RenderPlanValidationResult validation = publishedPlan->validate();
    if (validation.ready()) publishedPlan->prepareForPainting(validation);
#if defined(DEBUG) && DEBUG
    if (metrics) metrics->planValidationNanoseconds += validationTimer.elapsedNanoseconds();
#endif
    if (!validation.ready()) return reject(validation.machineReason);
    const DiagnosticTimer blockContainerTimer;

    std::shared_ptr<const BlockContainerRenderPlanSplit> publishedBlockContainers;
    if (!publishedPlan->blockContainerPlacements.empty()) {
        publishedBlockContainers = std::make_shared<const BlockContainerRenderPlanSplit>(BlockContainerPlanner::split(*publishedPlan));
        publishedBlockContainers->mainPlan.prepareForPainting(publishedBlockContainers->mainPlan.validate());
        for (const auto& host : publishedBlockContainers->containers) {
            host.renderPlan.prepareForPainting(host.renderPlan.validate());
            host.pinnedPlan.prepareForPainting(host.pinnedPlan.validate());
        }
    }

    const DiagnosticTimer swapTimer;
#if defined(DEBUG) && DEBUG
    if (metrics) {
        metrics->blockContainerSplitNanoseconds = publishedBlockContainers ? blockContainerTimer.elapsedNanoseconds() : 0;
        metrics->blockContainerCount = publishedBlockContainers ? publishedBlockContainers->containers.size() : 0;
        if (publishedBlockContainers) {
            metrics->copiedCommandCount += publishedBlockContainers->mainPlan.commands.size();
            for (const auto& host : publishedBlockContainers->containers) metrics->copiedCommandCount += host.renderPlan.commands.size() + host.pinnedPlan.commands.size();
        }
    }
#endif

    std::lock_guard<std::mutex> lock(publicationMutex);
    const std::shared_ptr<const RenderTree> targetTree = tree ? tree : (publishedDocument ? publishedDocument->tree : nullptr);
    if (!targetTree || !targetTree->layoutRoot() || !publishedPlan->sourceRenderSnapshot ||
        publishedPlan->sourceRenderSnapshot != targetTree->renderSnapshot()) return reject("render-tree-plan-mismatch");
    publishedDocument = std::make_shared<const PublishedRenderDocument>(PublishedRenderDocument{targetTree, publishedPlan, publishedBlockContainers, pendingRawContent_, pendingSourceContent_, pendingPresentationSourceEnd_});
    selectionController_.invalidate(publishedPlan->documentGeneration);
#if defined(DEBUG) && DEBUG
    if (metrics) metrics->publicationSwapNanoseconds = swapTimer.elapsedNanoseconds();
#endif
    return true;
}
std::shared_ptr<const RenderPlan> RenderDocument::renderPlan() const {
    const auto document = publicationSnapshot();
    return document ? document->plan : nullptr;
}
bool RenderDocument::usesResource(const std::string& resourceId) const {
    if (resourceId.empty()) return false;
    const std::shared_ptr<const RenderPlan> plan = renderPlan();
    if (!plan) return false;
    return std::any_of(plan->commands.begin(), plan->commands.end(), [&resourceId](const FrameRenderCommand& command) {
        return command.payload.resourceSizing && command.payload.resourceSizing->resourceId == resourceId;
    });
}
std::shared_ptr<const RenderPlan> RenderDocument::getMainRenderPlan() const {
    const auto document = publicationSnapshot();
    if (!document) return nullptr;
    return document->blockContainers ? std::shared_ptr<const RenderPlan>(document->blockContainers, &document->blockContainers->mainPlan) : document->plan;
}
std::shared_ptr<const BlockContainerRenderPlanSplit> RenderDocument::getBlockContainerRenderPlanSplit() const {
    const auto document = publicationSnapshot();
    return document ? document->blockContainers : nullptr;
}
std::shared_ptr<const RenderPlan> RenderDocument::getBlockContainerRenderPlan(size_t index, bool pinned) const {
    const std::shared_ptr<const BlockContainerRenderPlanSplit> blockContainers = getBlockContainerRenderPlanSplit();
    if (!blockContainers || index >= blockContainers->containers.size()) return nullptr;
    return std::shared_ptr<const RenderPlan>(blockContainers, pinned ? &blockContainers->containers[index].pinnedPlan : &blockContainers->containers[index].renderPlan);
}
std::shared_ptr<const RenderPlan> RenderDocument::getBlockContainerPlaybackPlan(size_t index, bool pinned, BlockPaintLayer layer) const {
    if (layer == BlockPaintLayer::Complete) return getBlockContainerRenderPlan(index, pinned);
    const auto publication = publicationSnapshot();
    const auto split = publication ? publication->blockContainers : nullptr;
    if (!split || index >= split->containers.size()) return {};
    std::lock_guard<std::mutex> lock(playbackMutex_);
    if (playbackLayerPublication_.lock() != publication || playbackLayerIndex_ != index) {
        for (auto& plans : playbackLayers_) for (auto& plan : plans) plan.reset();
        playbackLayerPublication_ = publication;
        playbackLayerIndex_ = index;
    }
    auto& cached = playbackLayers_[pinned ? 1 : 0][layer == BlockPaintLayer::Background ? 0 : 1];
    if (!cached) {
        const auto& source = pinned ? split->containers[index].pinnedPlan : split->containers[index].renderPlan;
        auto plan = BlockContainerPlanner::playbackLayer(source, layer);
        // A paint layer retains the publication receipt even if it contains no
        // glyphs. Validate against the original committed plan, not a new build.
        auto owned = std::make_shared<RenderPlan>(std::move(plan));
        owned->prepareForPainting(source.validationForPaint());
        cached = std::move(owned);
    }
    return cached;
}

void RenderDocument::mountBlockContainers(BlockContainerMountTarget& target) const {
    const std::shared_ptr<const BlockContainerRenderPlanSplit> blockContainers = getBlockContainerRenderPlanSplit();
    const size_t count = blockContainers ? blockContainers->containers.size() : 0;
    target.beginMount(count);
    if (blockContainers) {
        for (size_t index = 0; index < count; ++index) {
            const BlockContainerRenderPlan& host = blockContainers->containers[index];
            const std::shared_ptr<const RenderPlan> plan(blockContainers, &host.renderPlan);
            const std::shared_ptr<const RenderPlan> pinned(blockContainers, &host.pinnedPlan);
            target.mountContainer(index, host.spec, plan, pinned);
        }
    }
    target.endMount();
}

std::shared_ptr<const ActivateEvent> RenderDocument::createActivateEvent(double x, double y, EventOrigin origin) const {
    const auto document = publicationSnapshot();
    if (!document || !document->tree || !document->plan) return {};
    return eventDispatcher_.createActivateEvent(*document->tree, document->plan->documentGeneration, EventPoint(x, y), origin);
}

std::shared_ptr<const ActivateEvent> RenderDocument::createActivateEventForTarget(int targetIdentifier, EventOrigin origin) const {
    const auto document = publicationSnapshot();
    if (!document || !document->tree || !document->plan) return {};
    return eventDispatcher_.createActivateEventForTarget(*document->tree, document->plan->documentGeneration, targetIdentifier, origin);
}

std::shared_ptr<const SelectionEvent> RenderDocument::createSelectionEvent(double anchorX, double anchorY, double focusX, double focusY, SelectionPhase phase, EventOrigin origin) const {
    const auto document = publicationSnapshot();
    if (!document || !document->tree || !document->plan) return {};
    const std::shared_ptr<const RenderSnapshot>& layout = document->tree->renderSnapshot();
    if (!layout) return {};
    const EventPoint anchorPoint(anchorX, anchorY);
    const EventPoint focusPoint(focusX, focusY);
    const auto resolver = selectionResolverFor(document);
    SelectionUpdate update = selectionController_.transition(*resolver, document->plan->documentGeneration, phase, anchorPoint, focusPoint, SelectionGranularity::Word);
    if (!update.snapshot.valid()) return {};
    return eventDispatcher_.createSelectionEvent(document->plan->documentGeneration, anchorPoint, focusPoint, std::move(update.snapshot), phase, origin);
}

SelectionUpdate RenderDocument::selectionUpdate() const {
    const auto document = publicationSnapshot();
    return document && document->plan ? selectionController_.current(document->plan->documentGeneration) : SelectionUpdate();
}

std::shared_ptr<const SelectionEvent> RenderDocument::createSelectAllEvent(EventOrigin origin) const {
    const auto document = publicationSnapshot();
    if (!document || !document->tree || !document->plan || !document->tree->renderSnapshot()) return {};
    const auto resolver = selectionResolverFor(document);
    auto update = selectionController_.selectAll(*resolver, document->plan->documentGeneration);
    if (!update.active()) return {};
    return eventDispatcher_.createSelectionEvent(update.documentGeneration, update.anchorPoint, update.focusPoint, std::move(update.snapshot), SelectionPhase::End, origin);
}

SelectionSnapshot RenderDocument::resolveSelection(double anchorX, double anchorY, double focusX, double focusY, SelectionGranularity granularity, bool clampToContent) const {
    const auto document = publicationSnapshot();
    if (!document || !document->tree) return {};
    const auto resolver = selectionResolverFor(document);
    return resolver ? resolver->resolve(EventPoint(anchorX, anchorY), EventPoint(focusX, focusY), granularity, clampToContent) : SelectionSnapshot();
}

DefaultActionDecision RenderDocument::completeActivateEvent(const ActivateEvent& event, EventDisposition disposition) const {
    const auto document = publicationSnapshot();
    const uint64_t currentGeneration = document && document->plan ? document->plan->documentGeneration : 0;
    return eventDispatcher_.complete(event, disposition, currentGeneration);
}

std::string RenderDocument::getRawContent() const {
    std::lock_guard<std::mutex> lock(publicationMutex);
    return publishedDocument ? publishedDocument->rawContent : (pendingRawContent_ ? *pendingRawContent_ : std::string());
}

std::string RenderDocument::getSourceContent() const {
    std::lock_guard<std::mutex> lock(publicationMutex);
    return publishedDocument ? publishedDocument->sourceContent : (pendingSourceContent_ ? *pendingSourceContent_ : std::string());
}

bool RenderDocument::sourceExtends(const RenderDocument& previous) const {
    const auto before = previous.publicationSnapshot();
    const auto next = publicationSnapshot();
    if (!before || !next) return false;
    const auto& source = next->sourceContent;
    const auto& prefix = before->sourceContent;
    return source.size() >= prefix.size() && source.compare(0, prefix.size(), prefix) == 0;
}

int64_t RenderDocument::getPresentationSourceEnd() const {
    std::lock_guard<std::mutex> lock(publicationMutex);
    const size_t end = publishedDocument ? publishedDocument->presentationSourceEnd : pendingPresentationSourceEnd_;
    return end == std::string::npos ? -1 : static_cast<int64_t>(end);
}

void RenderDocument::setRawContent(std::string content) {
    std::lock_guard<std::mutex> lock(publicationMutex);
    pendingRawContent_ = std::make_shared<const std::string>(std::move(content));
}

void RenderDocument::setSourceContent(std::string content, size_t presentationSourceEnd) {
    std::lock_guard<std::mutex> lock(publicationMutex);
    pendingSourceContent_ = std::make_shared<const std::string>(std::move(content));
    pendingPresentationSourceEnd_ = presentationSourceEnd < pendingSourceContent_->size() ? presentationSourceEnd : std::string::npos;
}

HitTestResult RenderDocument::hitTest(double x, double y) const {
    std::shared_ptr<const RenderTree> tree = getRenderTree();
    return tree ? tree->hitTest(x, y) : HitTestResult();
}

std::vector<DocumentHeading> RenderDocument::getHeadings() const {
    const auto publication = publicationSnapshot();
    return publication && publication->tree ? publication->tree->renderSnapshot()->headings() : std::vector<DocumentHeading>();
}

std::vector<SelectionSnapshot> RenderDocument::findText(const std::string& query, bool caseSensitive, size_t limit) const {
    const auto publication = publicationSnapshot();
    if (query.empty() || limit == 0) return {};
    const auto resolver = selectionResolverFor(publication);
    return resolver ? resolver->findText(query, caseSensitive, limit) : std::vector<SelectionSnapshot>();
}

TextSummary RenderDocument::summarize(size_t lineLimit) const {
    const auto publication = publicationSnapshot();
    return publication && publication->tree ? SelectionResolver::summarize(*publication->tree->renderSnapshot(), publication->sourceContent, lineLimit) : TextSummary();
}

// Called only by the serialized stream builder after it has verified parser,
// resources, layout inputs and unchanged source/AST prefix blocks.
void RenderDocument::preparePlaybackFrom(const RenderDocument& previous, size_t stableBlocks) {
    const auto publication = publicationSnapshot();
    const auto old = previous.publicationSnapshot();
    if (!publication || !old || !publication->tree || !old->tree) return;
    const auto root = publication->tree->layoutRoot();
    const auto oldRoot = old->tree->layoutRoot();
    if (!root || !oldRoot || !stableBlocks || stableBlocks > root->children().size() || stableBlocks > oldRoot->children().size()) return;
    double bottom = 0.0;
    int sourceEnd = 0;
    for (size_t i = 0; i < stableBlocks; ++i) {
        const auto* node = root->children()[i];
        const auto* prior = oldRoot->children()[i];
        if (!samePlaybackRect(node->rect(), prior->rect()) || node->sourceRange().start != prior->sourceRange().start ||
            node->sourceRange().end != prior->sourceRange().end || !node->sourceRange().isValid()) return;
        bottom = std::max(bottom, node->rect().y + node->rect().height);
        sourceEnd = std::max(sourceEnd, node->sourceRange().end);
    }
    // Do not cut through an overlapping row or a block whose tail may reflow.
    for (size_t i = stableBlocks; i < root->children().size(); ++i) if (root->children()[i]->rect().y < bottom) return;
    for (size_t i = stableBlocks; i < oldRoot->children().size(); ++i) if (oldRoot->children()[i]->rect().y < bottom) return;
    const auto snapshot = publication->tree->renderSnapshot();
    if (!snapshot || !samePlaybackPrefix(*old->tree->renderSnapshot(), *snapshot, bottom)) return;
    std::shared_ptr<const PlaybackPlan> baseline;
    {
        std::lock_guard<std::mutex> lock(previous.playbackMutex_);
        if (previous.playbackSnapshot_.lock() == old->tree->renderSnapshot()) baseline = previous.playbackPlan_;
    }
    if (!baseline) return;
    auto prepared = std::make_shared<const PlaybackPlan>(PlaybackPlan::build(*snapshot, baseline.get(), bottom, sourceEnd));
    std::lock_guard<std::mutex> lock(playbackMutex_);
    playbackPlan_ = std::move(prepared);
    playbackSnapshot_ = snapshot;
}

std::shared_ptr<const PlaybackPlan> RenderDocument::playbackPlanFor(const std::shared_ptr<const PublishedRenderDocument>& publication) const {
    const auto snapshot = publication && publication->tree ? publication->tree->renderSnapshot() : nullptr;
    if (!snapshot) return {};
    std::lock_guard<std::mutex> lock(playbackMutex_);
    if (!playbackPlan_ || playbackSnapshot_.lock() != snapshot) {
        playbackPlan_ = std::make_shared<const PlaybackPlan>(PlaybackPlan::build(*snapshot));
        playbackSnapshot_ = snapshot;
    }
    return playbackPlan_;
}

double RenderDocument::advancePlaybackProgress(double progress, double budget, const std::vector<PlaybackViewport>& overrides, double* remainingBudget) const {
    if (remainingBudget) *remainingBudget = 0;
    const auto plan = playbackPlanFor(publicationSnapshot());
    return plan ? plan->advance(progress, budget, overrides, remainingBudget) : 0.0;
}

PlaybackFrame RenderDocument::playbackFrame(double progress, int resumeSource, bool includeText, int visualSourceStart) const {
    const auto publication = publicationSnapshot();
    const auto plan = playbackPlanFor(publication);
    auto frame = plan ? plan->frame(progress, resumeSource, includeText, visualSourceStart) : PlaybackFrame{};
    // Explicit terminal line breaks have no glyph. Use published visible text,
    // never the held-back Markdown suffix, to anchor the insertion line.
    if (frame.complete && frame.hasTrailingCaret && frame.trailingBlockContainerId.empty() &&
        !publication->rawContent.empty() && publication->rawContent.back() == '\n') {
        frame.trailingCaret.x = frame.trailingRightToLeft ? publication->tree->renderSnapshot()->layoutWidth() : 0.0;
        frame.trailingCaret.y = std::max(frame.trailingCaret.y + frame.trailingCaret.height,
            frame.contentHeight - frame.trailingCaret.height);
    }
    return frame;
}

AccessibilitySnapshot RenderDocument::getAccessibilitySnapshot() const {
    const auto publication = publicationSnapshot();
    AccessibilitySnapshot snapshot;
    std::vector<AccessibilityDocumentIdentity> identities;
    uint64_t activeGeneration = 0;
    {
        std::lock_guard<std::mutex> lock(accessibilityIdentityMutex);
        if (accessibilityPublication_.lock() != publication) {
            accessibilitySnapshot_ = publication && publication->tree ? buildAccessibilitySnapshot(*publication->tree, 0, publication->sourceContent) : AccessibilitySnapshot();
            accessibilityPublication_ = publication;
        }
        snapshot = accessibilitySnapshot_;
        identities = accessibilityDocumentIdentities;
        activeGeneration = accessibilityDocumentIdentityGeneration;
    }
    applyAccessibilityDocumentIdentities(snapshot, identities, activeGeneration);
    return snapshot;
}

void RenderDocument::setAccessibilityDocumentIdentity(uint64_t generation, int nodeId, uint64_t hostId, const std::string& stableId) {
    if (generation == 0) return;
    std::lock_guard<std::mutex> lock(accessibilityIdentityMutex);
    if (generation < accessibilityDocumentIdentityGeneration) return;
    if (generation > accessibilityDocumentIdentityGeneration) {
        accessibilityDocumentIdentities.clear();
        accessibilityDocumentIdentityGeneration = generation;
    }
    auto found = std::find_if(accessibilityDocumentIdentities.begin(), accessibilityDocumentIdentities.end(),
        [&](const AccessibilityDocumentIdentity& identity) { return identity.nodeId == nodeId; });
    if (hostId == 0 || stableId.empty()) {
        if (found != accessibilityDocumentIdentities.end()) accessibilityDocumentIdentities.erase(found);
        return;
    }
    if (found == accessibilityDocumentIdentities.end()) {
        accessibilityDocumentIdentities.push_back({generation, nodeId, hostId, stableId});
    } else {
        found->generation = generation;
        found->hostId = hostId;
        found->stableId = stableId;
    }
}

bool RenderDocument::replaceAccessibilityDocumentIdentities(uint64_t generation, const std::vector<AccessibilityDocumentIdentity>& identities) {
    if (generation == 0) return false;
    std::lock_guard<std::mutex> lock(accessibilityIdentityMutex);
    if (generation < accessibilityDocumentIdentityGeneration) return false;
    std::vector<AccessibilityDocumentIdentity> next;
    next.reserve(identities.size());
    for (const auto& identity : identities) {
        if (identity.generation != generation || identity.nodeId < 0 || identity.hostId == 0 || identity.stableId.empty()) continue;
        const auto duplicate = std::find_if(next.begin(), next.end(), [&](const AccessibilityDocumentIdentity& value) {
                return value.nodeId == identity.nodeId;
            });
        if (duplicate == next.end()) next.push_back(identity);
    }
    accessibilityDocumentIdentityGeneration = generation;
    accessibilityDocumentIdentities = std::move(next);
    return true;
}

void RenderDocument::clearAccessibilityDocumentIdentities(uint64_t generation) {
    if (generation == 0) return;
    std::lock_guard<std::mutex> lock(accessibilityIdentityMutex);
    if (generation < accessibilityDocumentIdentityGeneration) return;
    accessibilityDocumentIdentityGeneration = generation;
    accessibilityDocumentIdentities.clear();
}

}
