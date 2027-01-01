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
#include "CodeBlockRenderNode.h"
#include "ParagraphRenderNode.h"
#include "ParagraphFragmentBuilder.h"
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
bool samePlaybackPrefix(const RenderSnapshot& a, const RenderSnapshot& b, double bottom, double tolerance = 0.0) {
    const auto relevant = [bottom](const FrameRenderItem& item) {
        return item.rect.y < bottom && (textgeometry::isSelectable(item) || item.type == FrameTypeTableCell ||
            (item.type == FrameTypeCustomView && !item.isContainerChrome) ||
            item.semantic == RenderSemantic::HorizontalRule || item.semantic == RenderSemantic::CodeBlock ||
            item.semantic == RenderSemantic::ListMarker || item.semantic == RenderSemantic::QuoteRule || item.semantic == RenderSemantic::CodeLineNumber);
    };
    // Never skip a run crossing the playback cut, even when its owner is
    // identical. A crossing decoration or glyph still needs the exact test.
    const size_t shared = a.fragments().sharedPrefix(b.fragments(),
        [bottom](const auto& metrics) { return metrics.bottom <= bottom; });
    auto left = a.fragments().iteratorAt(shared), right = b.fragments().iteratorAt(shared);
    for (;;) {
        while (left != a.fragments().end() && !relevant(*left)) ++left;
        while (right != b.fragments().end() && !relevant(*right)) ++right;
        if (left == a.fragments().end() || right == b.fragments().end())
            return left == a.fragments().end() && right == b.fragments().end();
        const auto& x = *left++; const auto& y = *right++;
        if (x.rect.y + x.rect.height > bottom + tolerance || y.rect.y + y.rect.height > bottom + tolerance || !samePlaybackRect(x.rect, y.rect) ||
            x.id != y.id || x.parentId != y.parentId || x.type != y.type || x.semantic != y.semantic ||
            x.isContainerChrome != y.isContainerChrome || x.sourceRange.start != y.sourceRange.start || x.sourceRange.end != y.sourceRange.end ||
            x.markdownRegion != y.markdownRegion || x.blockContainerId() != y.blockContainerId() || x.interactionData().accessibilityLabel != y.interactionData().accessibilityLabel ||
            x.textData().text != y.textData().text || x.decodedTextOffset != y.decodedTextOffset || x.baseline != y.baseline ||
            x.lineIndex != y.lineIndex || x.paintOrder != y.paintOrder || !samePlaybackRun(x.retainedGlyphRun, y.retainedGlyphRun)) return false;
    }
}

// A growing fence is not a stable AST block. Its completed lines can still
// share playback rows when the builder has retained their exact transactions.
// Only extend through the final top-level fence. Its mutable last line and any
// line after a changed highlight, wrap or gutter are always projected anew.
void extendCodePrefix(const RenderNode& root, const RenderNode& oldRoot, size_t stable,
                      const RenderSnapshot& snapshot, const RenderSnapshot& oldSnapshot,
                      double& bottom, int& sourceEnd) {
    if (oldRoot.children().size() != stable + 1) return;
    const auto* block = dynamic_cast<const CodeBlockRenderNode*>(root.children()[stable]);
    const auto* prior = dynamic_cast<const CodeBlockRenderNode*>(oldRoot.children()[stable]);
    if (!block || !prior || block->rect().x != prior->rect().x || block->rect().y != prior->rect().y ||
        block->rect().y < bottom || block->sourceRange().start != prior->sourceRange().start ||
        !block->blockContainerPlacement() || !prior->blockContainerPlacement()) return;
    const auto& hosts = snapshot.blockContainerPlacements();
    const auto& oldHosts = oldSnapshot.blockContainerPlacements();
    if (hosts.empty() || oldHosts.empty() || hosts.back().identifier != oldHosts.back().identifier ||
        hosts.back().pinnedLeadingWidth != oldHosts.back().pinnedLeadingWidth) return;
    const auto lines = block->children(), before = prior->children();
    const size_t count = std::min(lines.size(), before.size());
    const auto& items = block->localRenderItems();
    const auto& oldItems = prior->localRenderItems();
    if ((items.size() > 1) != (oldItems.size() > 1)) return;
    size_t shared = 0;
    while (shared < lines.prefix() && shared < before.prefix() && lines.page(shared) == before.page(shared))
        shared += CodeLinePage::capacity;
    if (shared && shared < count) {
        if (lines[shared]->rect().y != before[shared]->rect().y) return;
        bottom = block->rect().y + lines[shared]->rect().y;
        sourceEnd = std::max(sourceEnd, lines[shared - 1]->sourceRange().end);
    }
    for (size_t i = shared; i + 1 < count; ++i) {
        const auto* line = lines[i];
        if (!line->reusesCommittedLayout() || !line->paragraphTransaction() ||
            line->paragraphTransaction() != before[i]->paragraphTransaction() ||
            !samePlaybackRect(line->rect(), before[i]->rect()) ||
            !line->sourceRange().isValid() || lines[i + 1]->rect().y != before[i + 1]->rect().y) break;
        if (items.size() > 1 && (i + 1 >= items.size() || i + 1 >= oldItems.size() ||
            !samePlaybackRect(items[i + 1].rect, oldItems[i + 1].rect))) break;
        const double nextTop = block->rect().y + lines[i + 1]->rect().y;
        if (nextTop <= bottom || line->rect().height <= 0) break;
        bottom = nextTop;
        sourceEnd = std::max(sourceEnd, line->sourceRange().end);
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
    for (size_t i = 0; i < plan->commands.size(); ++i) {
        const auto& command = plan->commands.publishedAt(i);
        const FrameRect& rect = command.payload.visibleRect;
        if (rect.width <= 0.0 || rect.height <= 0.0) continue;
        width = std::max(width, rect.x + rect.width);
        height = std::max(height, rect.y + rect.height);
    }
    return width > 0.0 && height > 0.0;
}

bool RenderDocument::renderTreeGeometry(const std::shared_ptr<const RenderTree>& tree, double& width, double& height) {
    if (!tree || !tree->renderSnapshot()) return false;
    width = tree->renderSnapshot()->layoutWidth();
    height = tree->renderSnapshot()->layoutHeight();
    return width > 0.0 || height > 0.0;
}

int RenderDocument::getDocumentHeight() const {
    const auto document = presentationSnapshot();
    if (!document) return 0;
    double width = 0.0;
    double height = 0.0;
    if (renderTreeGeometry(document->tree, width, height) || directPlanGeometry(document->plan, width, height)) {
        return static_cast<int>(height + 0.99);
    }
    return 0;
}

int RenderDocument::getDocumentWidth() const {
    const auto document = presentationSnapshot();
    if (!document) return 0;
    double width = 0.0;
    double height = 0.0;
    if (renderTreeGeometry(document->tree, width, height) || directPlanGeometry(document->plan, width, height)) {
        return static_cast<int>(width + 0.99);
    }
    return 0;
}

uint64_t RenderDocument::PublishedRenderDocument::documentGeneration() const {
    if (plan) return plan->documentGeneration;
    return blockContainers ? blockContainers->mainPlan.documentGeneration : 0;
}

std::shared_ptr<const RenderDocument::PublishedRenderDocument> RenderDocument::ensureCompletePublication() const {
    std::lock_guard<std::mutex> lock(publicationMutex);
    const auto& p = publishedDocument;
    if (!p || p->plan || !p->blockContainers) return p;
    if (!combinedPublication_) {
        // Only builder-generated plans may be deferred. Reconstruct from the
        // immutable snapshot, keeping the exact configuration of this revision.
        const auto& main = p->blockContainers->mainPlan;
        auto full = std::make_shared<RenderPlan>(p->tree->buildRenderPlan());
        full->fontSize = main.fontSize;
        full->fontName = main.fontName;
        full->documentGeneration = main.documentGeneration;
        full->publicationReceipt = main.publicationReceipt;
        full->prepareForPainting(full->validate());
        combinedPublication_ = std::make_shared<const PublishedRenderDocument>(p->tree, std::move(full),
            p->blockContainers, p->rawStorage_, p->sourceStorage_, p->presentationSourceEnd);
    }
    return combinedPublication_;
}

std::shared_ptr<const RenderDocument::PublishedRenderDocument> RenderDocument::presentationSnapshot() const {
    std::lock_guard<std::mutex> lock(publicationMutex);
    return publishedDocument;
}

std::shared_ptr<RenderDocument> RenderDocument::withPendingSource(const std::string& source, size_t presentationSourceEnd) const {
    return withPendingSnapshot(std::make_shared<const std::string>(source), presentationSourceEnd);
}

std::shared_ptr<RenderDocument> RenderDocument::withPendingSnapshot(const std::shared_ptr<const std::string>& snapshot, size_t presentationSourceEnd) const {
    if (!snapshot) return {};
    const auto& source = *snapshot;
    const auto publication = presentationSnapshot();
    if (!publication || publication->presentationSourceEnd == std::string::npos || publication->presentationSourceEnd != presentationSourceEnd ||
        presentationSourceEnd >= source.size() || publication->sourceContent.size() < presentationSourceEnd ||
        source.compare(0, presentationSourceEnd, publication->sourceContent, 0, presentationSourceEnd) != 0) return {};
    return copyPublication(*publication, publication->tree, snapshot);
}

std::shared_ptr<RenderDocument> RenderDocument::displayCopy() const {
    const auto publication = presentationSnapshot();
    if (!publication || !publication->tree || !publication->tree->renderSnapshot()) return {};
    auto tree = std::shared_ptr<const RenderTree>(new RenderTree(publication->tree->renderSnapshot()));
    return copyPublication(*publication, tree, publication->sourceStorage_);
}

std::shared_ptr<RenderDocument> RenderDocument::copyPublication(const PublishedRenderDocument& publication,
    const std::shared_ptr<const RenderTree>& tree, const std::shared_ptr<const std::string>& source) const {
    auto document = std::make_shared<RenderDocument>();
    document->publishedDocument = std::make_shared<const PublishedRenderDocument>(tree, publication.plan,
        publication.blockContainers, publication.rawStorage_, source, publication.presentationSourceEnd);
    document->pendingRawContent_ = publication.rawStorage_;
    document->pendingSourceContent_ = source;
    document->pendingPresentationSourceEnd_ = publication.presentationSourceEnd;
    // Both paths keep exactly the original geometry and visible source mapping.
    if (tree) {
        std::lock_guard<std::mutex> lock(playbackMutex_);
        if (playbackPlan_ && playbackSnapshot_.lock() == tree->renderSnapshot()) {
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
    const auto document = presentationSnapshot();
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

bool RenderDocument::publishRenderDocument(const std::shared_ptr<const RenderPlan>& publishedPlan,
    const std::shared_ptr<const RenderTree>& tree, RenderBuildMetrics* metrics, std::string* rejectionReason,
    std::shared_ptr<const BlockContainerRenderPlanSplit> publishedBlockContainers) {
    const bool splitOnly = bool(publishedBlockContainers);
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
    if (!splitOnly && validation.ready()) publishedPlan->prepareForPainting(validation);
#if defined(DEBUG) && DEBUG
    if (metrics) metrics->planValidationNanoseconds += validationTimer.elapsedNanoseconds();
#endif
    if (!validation.ready()) return reject(validation.machineReason);
    const DiagnosticTimer blockContainerTimer;

    if (!publishedPlan->blockContainerPlacements.empty()) {
        if (!splitOnly) publishedBlockContainers = std::make_shared<const BlockContainerRenderPlanSplit>(BlockContainerPlanner::split(*publishedPlan));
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
        if (publishedBlockContainers && !splitOnly) {
            metrics->copiedCommandCount += publishedBlockContainers->mainPlan.commands.size();
            for (const auto& host : publishedBlockContainers->containers) metrics->copiedCommandCount += host.renderPlan.commands.size() + host.pinnedPlan.commands.size();
        }
    }
#endif

    std::lock_guard<std::mutex> lock(publicationMutex);
    const std::shared_ptr<const RenderTree> targetTree = tree ? tree : (publishedDocument ? publishedDocument->tree : nullptr);
    // Display copies keep the exact immutable snapshot. Republish against that
    // identity even when the construction root has already been released.
    if (!targetTree || !publishedPlan->sourceRenderSnapshot ||
        publishedPlan->sourceRenderSnapshot != targetTree->renderSnapshot()) return reject("render-tree-plan-mismatch");
    publishedDocument = std::make_shared<const PublishedRenderDocument>(targetTree, splitOnly ? nullptr : publishedPlan,
        publishedBlockContainers, pendingRawContent_, pendingSourceContent_, pendingPresentationSourceEnd_);
    combinedPublication_.reset();
    selectionController_.invalidate(publishedPlan->documentGeneration);
#if defined(DEBUG) && DEBUG
    if (metrics) metrics->publicationSwapNanoseconds = swapTimer.elapsedNanoseconds();
#endif
    return true;
}
std::shared_ptr<const RenderPlan> RenderDocument::renderPlan() const {
    const auto document = ensureCompletePublication();
    return document ? document->plan : nullptr;
}
bool RenderDocument::usesResource(const std::string& resourceId) const {
    if (resourceId.empty()) return false;
    const auto p = presentationSnapshot();
    if (!p) return false;
    const auto contains = [&resourceId](const RenderPlan& plan) {
        for (size_t i = 0; i < plan.commands.size(); ++i) {
            const auto& sizing = plan.commands.publishedAt(i).payload.resourceSizing;
            if (sizing && sizing->resourceId == resourceId) return true;
        }
        return false;
    };
    if (p->plan) return contains(*p->plan);
    if (!p->blockContainers) return false;
    if (contains(p->blockContainers->mainPlan)) return true;
    for (const auto& host : p->blockContainers->containers) if (contains(host.renderPlan) || contains(host.pinnedPlan)) return true;
    return false;
}
std::shared_ptr<const RenderPlan> RenderDocument::getMainRenderPlan() const {
    const auto document = presentationSnapshot();
    if (!document) return nullptr;
    return document->blockContainers ? std::shared_ptr<const RenderPlan>(document->blockContainers, &document->blockContainers->mainPlan) : document->plan;
}
std::shared_ptr<const BlockContainerRenderPlanSplit> RenderDocument::getBlockContainerRenderPlanSplit() const {
    const auto document = presentationSnapshot();
    return document ? document->blockContainers : nullptr;
}
std::shared_ptr<const RenderPlan> RenderDocument::getBlockContainerRenderPlan(size_t index, bool pinned) const {
    const std::shared_ptr<const BlockContainerRenderPlanSplit> blockContainers = getBlockContainerRenderPlanSplit();
    if (!blockContainers || index >= blockContainers->containers.size()) return nullptr;
    return std::shared_ptr<const RenderPlan>(blockContainers, pinned ? &blockContainers->containers[index].pinnedPlan : &blockContainers->containers[index].renderPlan);
}
std::shared_ptr<const RenderPlan> RenderDocument::getBlockContainerRecordingPlan(size_t index, bool pinned, BlockPaintLayer layer) const {
    auto source = getBlockContainerRenderPlan(index, pinned);
    if (!source || layer == BlockPaintLayer::Complete) return source;
    // A recorder consumes the layer once. Keep validation in the painter but
    // skip the glyph summary and spatial index intended for repeated redraws.
    auto selection = BlockContainerPlanner::playbackLayerImpl(*source, layer, true);
    // The frozen command storage owns the payloads. A deferred recorder must
    // not keep the layout tree alive through the source snapshot.
    selection.sourceRenderSnapshot.reset();
    return std::make_shared<const RenderPlan>(std::move(selection));
}
std::shared_ptr<const RenderPlan> RenderDocument::getBlockContainerPlaybackPlan(size_t index, bool pinned, BlockPaintLayer layer) const {
    if (layer == BlockPaintLayer::Complete) return getBlockContainerRenderPlan(index, pinned);
    const auto publication = presentationSnapshot();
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
        auto plan = BlockContainerPlanner::playbackLayerImpl(source, layer, true);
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
    const auto document = presentationSnapshot();
    if (!document || !document->tree) return {};
    return eventDispatcher_.createActivateEvent(*document->tree, document->documentGeneration(), EventPoint(x, y), origin);
}

std::shared_ptr<const ActivateEvent> RenderDocument::createActivateEventForTarget(int targetIdentifier, EventOrigin origin) const {
    const auto document = presentationSnapshot();
    if (!document || !document->tree) return {};
    return eventDispatcher_.createActivateEventForTarget(*document->tree, document->documentGeneration(), targetIdentifier, origin);
}

std::shared_ptr<const SelectionEvent> RenderDocument::createSelectionEvent(double anchorX, double anchorY, double focusX, double focusY, SelectionPhase phase, EventOrigin origin) const {
    const auto document = presentationSnapshot();
    if (!document || !document->tree) return {};
    const std::shared_ptr<const RenderSnapshot>& layout = document->tree->renderSnapshot();
    if (!layout) return {};
    const EventPoint anchorPoint(anchorX, anchorY);
    const EventPoint focusPoint(focusX, focusY);
    const auto resolver = selectionResolverFor(document);
    SelectionUpdate update = selectionController_.transition(*resolver, document->documentGeneration(), phase, anchorPoint, focusPoint, SelectionGranularity::Word);
    if (!update.snapshot.valid()) return {};
    return eventDispatcher_.createSelectionEvent(document->documentGeneration(), anchorPoint, focusPoint, std::move(update.snapshot), phase, origin);
}

SelectionUpdate RenderDocument::selectionUpdate() const {
    const auto document = presentationSnapshot();
    return document ? selectionController_.current(document->documentGeneration()) : SelectionUpdate();
}

std::shared_ptr<const SelectionEvent> RenderDocument::createSelectAllEvent(EventOrigin origin) const {
    const auto document = presentationSnapshot();
    if (!document || !document->tree || !document->tree->renderSnapshot()) return {};
    const auto resolver = selectionResolverFor(document);
    auto update = selectionController_.selectAll(*resolver, document->documentGeneration());
    if (!update.active()) return {};
    return eventDispatcher_.createSelectionEvent(update.documentGeneration, update.anchorPoint, update.focusPoint, std::move(update.snapshot), SelectionPhase::End, origin);
}

SelectionSnapshot RenderDocument::resolveSelection(double anchorX, double anchorY, double focusX, double focusY, SelectionGranularity granularity, bool clampToContent) const {
    const auto document = presentationSnapshot();
    if (!document || !document->tree) return {};
    const auto resolver = selectionResolverFor(document);
    return resolver ? resolver->resolve(EventPoint(anchorX, anchorY), EventPoint(focusX, focusY), granularity, clampToContent) : SelectionSnapshot();
}

DefaultActionDecision RenderDocument::completeActivateEvent(const ActivateEvent& event, EventDisposition disposition) const {
    const auto document = presentationSnapshot();
    const uint64_t currentGeneration = document ? document->documentGeneration() : 0;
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
    const auto before = previous.presentationSnapshot();
    const auto next = presentationSnapshot();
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
    setSourceSnapshot(std::make_shared<const std::string>(std::move(content)), presentationSourceEnd);
}

void RenderDocument::setSourceSnapshot(std::shared_ptr<const std::string> source, size_t presentationSourceEnd) {
    std::lock_guard<std::mutex> lock(publicationMutex);
    pendingSourceContent_ = std::move(source);
    pendingPresentationSourceEnd_ = presentationSourceEnd < pendingSourceContent_->size() ? presentationSourceEnd : std::string::npos;
}

HitTestResult RenderDocument::hitTest(double x, double y) const {
    std::shared_ptr<const RenderTree> tree = getRenderTree();
    return tree ? tree->hitTest(x, y) : HitTestResult();
}

std::vector<DocumentHeading> RenderDocument::getHeadings() const {
    const auto publication = presentationSnapshot();
    return publication && publication->tree ? publication->tree->renderSnapshot()->headings() : std::vector<DocumentHeading>();
}

std::vector<SelectionSnapshot> RenderDocument::findText(const std::string& query, bool caseSensitive, size_t limit) const {
    const auto publication = presentationSnapshot();
    if (query.empty() || limit == 0) return {};
    const auto resolver = selectionResolverFor(publication);
    return resolver ? resolver->findText(query, caseSensitive, limit) : std::vector<SelectionSnapshot>();
}

TextSummary RenderDocument::summarize(size_t lineLimit) const {
    const auto publication = presentationSnapshot();
    return publication && publication->tree ? SelectionResolver::summarize(*publication->tree->renderSnapshot(), publication->sourceContent, lineLimit) : TextSummary();
}

// Called only by the serialized stream builder after it has verified parser,
// resources, layout inputs and unchanged source/AST prefix blocks.
void RenderDocument::preparePlaybackFrom(const RenderDocument& previous, size_t stableBlocks, textgeometry::PlaybackBuildScratch& scratch) {
    const auto publication = presentationSnapshot();
    const auto old = previous.presentationSnapshot();
    if (!publication || !old || !publication->tree || !old->tree) return;
    const auto root = publication->tree->layoutRoot();
    const auto oldRoot = old->tree->layoutRoot();
    if (!root || !oldRoot || stableBlocks > root->children().size() || stableBlocks > oldRoot->children().size()) return;
    double bottom = 0.0;
    int sourceEnd = 0;
    for (size_t i = 0; i < stableBlocks; ++i) {
        const auto* node = root->children()[i];
        const auto* prior = oldRoot->children()[i];
        if (!samePlaybackRect(node->rect(), prior->rect()) || node->sourceRange().start != prior->sourceRange().start ||
            node->sourceRange().end != prior->sourceRange().end || !node->sourceRange().isValid()) {
            // Appending a paragraph changes the former last paragraph's trailing
            // spacing. Keep validating the prefix strictly before the first change.
            if (!i) return;
            stableBlocks = i;
            break;
        }
        bottom = std::max(bottom, node->rect().y + node->rect().height);
        sourceEnd = std::max(sourceEnd, node->sourceRange().end);
    }
    // Row bottoms can round a fraction of a point past their layout block.
    // Move the cut into the gap (at most the row grouping tolerance), never
    // beyond the first mutable block in either layout. Keep exact geometry
    // and crossing-row checks on both sides of the cut.
    double cut = bottom + 0.01;
    for (size_t i = stableBlocks; i < root->children().size(); ++i) cut = std::min(cut, root->children()[i]->rect().y);
    for (size_t i = stableBlocks; i < oldRoot->children().size(); ++i) cut = std::min(cut, oldRoot->children()[i]->rect().y);
    if (cut < bottom) return;
    bottom = cut;
    const auto snapshot = publication->tree->renderSnapshot();
    const auto oldSnapshot = old->tree->renderSnapshot();
    if (!snapshot || !oldSnapshot || (stableBlocks && !samePlaybackPrefix(*oldSnapshot, *snapshot, bottom))) return;
    if (root->children().size() == stableBlocks + 1 &&
        root->children()[stableBlocks]->kind() == RenderNodeKind::CodeBlock &&
        publication->sourceContent.size() >= old->sourceContent.size() &&
        publication->sourceContent.compare(0, old->sourceContent.size(), old->sourceContent) == 0) {
        extendCodePrefix(*root, *oldRoot, stableBlocks, *snapshot, *oldSnapshot, bottom, sourceEnd);
    }
    // A growing final paragraph has no stable AST block of its own. Extend
    // only through fully projected lines, with the same snapshot checks as
    // stable blocks. PlaybackPlan also rejects rows crossing either boundary.
    if (root->children().size() == stableBlocks + 1 && oldRoot->children().size() == stableBlocks + 1) {
        const auto* tail = dynamic_cast<const ParagraphRenderNode*>(root->children()[stableBlocks]);
        const auto* projection = tail ? tail->fragmentProjection().get() : nullptr;
        if (projection && projection->reusedLines && tail->paragraphTransaction() &&
            publication->sourceContent.size() >= old->sourceContent.size() &&
            publication->sourceContent.compare(0, old->sourceContent.size(), old->sourceContent) == 0) {
            const auto& lines = tail->paragraphTransaction()->paragraphFrame.lines;
            const auto& end = lines[projection->reusedLines - 1];
            // Frame positions use float, line accumulation uses double. Cut
            // no later than the first mutable glyph in either projection.
            double edge = tail->rect().y + lines[projection->reusedLines].y;
            const auto clampToTail = [&](const ParagraphRenderNode& node) {
                const auto& fragments = node.fragmentProjection()->fragments;
                for (size_t i = fragments.size(); i > 0; --i) {
                    const auto& item = fragments[i - 1];
                    if (static_cast<size_t>(item.lineIndex) < projection->reusedLines) break;
                    edge = std::min(edge, node.rect().y + item.rect.y);
                }
            };
            clampToTail(*tail);
            const auto* prior = dynamic_cast<const ParagraphRenderNode*>(oldRoot->children()[stableBlocks]);
            if (prior && prior->fragmentProjection()) clampToTail(*prior);
            if (edge > bottom && !end.children.empty() && end.children.back().item.sourceRange.isValid() &&
                samePlaybackPrefix(*oldSnapshot, *snapshot, edge, PlaybackPlan::rowOverlapTolerance)) {
                bottom = edge;
                sourceEnd = std::max(sourceEnd, end.children.back().item.sourceRange.end);
            }
        }
    }
    // The table itself grows. Only its leading rows with retained cells
    // and unchanged column geometry are candidates for playback reuse.
    if (root->children().size() == stableBlocks + 1 && oldRoot->children().size() == stableBlocks + 1 &&
        root->children()[stableBlocks]->kind() == RenderNodeKind::Table &&
        oldRoot->children()[stableBlocks]->kind() == RenderNodeKind::Table &&
        publication->sourceContent.size() >= old->sourceContent.size() &&
        publication->sourceContent.compare(0, old->sourceContent.size(), old->sourceContent) == 0) {
        const auto* table = root->children()[stableBlocks];
        double edge = bottom;
        bool done = false;
        for (const auto* section : table->children()) {
            for (const auto* row : section->children()) {
                if (!row->reusesCommittedLayout()) { done = true; break; }
                edge = table->rect().y + section->rect().y + row->rect().y + row->rect().height;
            }
            if (done) break;
        }
        // Preserve all source, glyph, geometry and interaction checks at the cut.
        if (edge > bottom && old->sourceContent.size() <= static_cast<size_t>(std::numeric_limits<int>::max()) &&
            samePlaybackPrefix(*oldSnapshot, *snapshot, edge)) {
            bottom = edge;
            sourceEnd = static_cast<int>(old->sourceContent.size());
        }
    }
    if (!sourceEnd) return;
    std::shared_ptr<const PlaybackPlan> baseline;
    {
        std::lock_guard<std::mutex> lock(previous.playbackMutex_);
        if (previous.playbackSnapshot_.lock() == old->tree->renderSnapshot()) baseline = previous.playbackPlan_;
    }
    if (!baseline) return;
    auto prepared = std::make_shared<const PlaybackPlan>(PlaybackPlan::buildWithScratch(*snapshot, baseline.get(), bottom, sourceEnd, scratch));
    std::lock_guard<std::mutex> lock(playbackMutex_);
    playbackPlan_ = std::move(prepared);
    playbackSnapshot_ = snapshot;
}

void RenderDocument::discardPlaybackCaches() const {
    // Concurrent callers keep their existing shared references. Drop the last
    // references outside the lock, without touching the final display plans.
    std::shared_ptr<const PlaybackPlan> plan;
    std::shared_ptr<const RenderPlan> layers[2][2];
    {
        std::lock_guard<std::mutex> lock(playbackMutex_);
        plan.swap(playbackPlan_);
        playbackSnapshot_.reset();
        playbackLayerPublication_.reset();
        playbackLayerIndex_ = static_cast<size_t>(-1);
        std::swap(layers, playbackLayers_);
    }
}

std::shared_ptr<const PlaybackPlan> RenderDocument::playbackPlanFor(const std::shared_ptr<const PublishedRenderDocument>& publication,
    textgeometry::PlaybackBuildScratch* scratch) const {
    const auto snapshot = publication && publication->tree ? publication->tree->renderSnapshot() : nullptr;
    if (!snapshot) return {};
    std::lock_guard<std::mutex> lock(playbackMutex_);
    if (!playbackPlan_ || playbackSnapshot_.lock() != snapshot) {
        playbackPlan_ = std::make_shared<const PlaybackPlan>(scratch ?
            PlaybackPlan::buildWithScratch(*snapshot, nullptr, 0, 0, *scratch) : PlaybackPlan::build(*snapshot));
        playbackSnapshot_ = snapshot;
    }
    return playbackPlan_;
}

double RenderDocument::advancePlaybackProgress(double progress, double budget, const std::vector<PlaybackViewport>& overrides, double* remainingBudget) const {
    if (remainingBudget) *remainingBudget = 0;
    const auto plan = playbackPlanFor(presentationSnapshot());
    return plan ? plan->advance(progress, budget, overrides, remainingBudget) : 0.0;
}

PlaybackFrame RenderDocument::playbackFrame(double progress, int resumeSource, bool includeText, int visualSourceStart) const {
    const auto publication = presentationSnapshot();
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
    const auto publication = presentationSnapshot();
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
