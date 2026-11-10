//
//  RenderSnapshot.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "RenderSnapshot.h"
#include "DiagnosticTimer.h"

#include "GlyphRunPaint.h"
#include "ParagraphFragmentBuilder.h"
#include "ParagraphRenderNode.h"
#include "RenderNode.h"
#include "UnicodeUtil.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <unordered_set>

namespace md {
namespace {

struct LayoutProjection {
    std::vector<FrameRenderItem> fragments;
    std::vector<BlockContainerPlacement> blockContainerPlacements;
    std::vector<DocumentHeading> headings;
    uint64_t documentGeneration = 0;
    TextPublicationOutcome publicationOutcome = TextPublicationOutcome::Committed;
    FramePublicationReceipt publicationReceipt;
    RenderBuildMetrics* metrics = nullptr;
};

std::string resolvedStyleToken(const std::string& local, const std::string& inherited) {
    // Keep diagnostic labels readable without using them to resolve layout or paint behavior.
    if (local.empty()) return inherited;
    if (inherited.rfind("heading.", 0) == 0 && local.rfind("heading.", 0) != 0) return inherited + "." + local;
    return local;
}

std::string blockContainerIdentifier(const BlockContainerPlacement& placement, SourceRange sourceRange, size_t index) {
    if (!placement.identifier.empty()) return placement.identifier;
    const char* kind = placement.kind == BlockContainerKind::Table ? "table" : "code-block";
    if (sourceRange.isValid()) return std::string("block-container:") + kind + ":" + std::to_string(sourceRange.start);
    return std::string("block-container:") + kind + ":" + std::to_string(index);
}

BlockContainerPlacement absoluteBlockContainerPlacement(const RenderNode& object, const FrameRect& absoluteRect, size_t index) {
    BlockContainerPlacement placement = *object.blockContainerPlacement();
    placement.viewport.x += absoluteRect.x;
    placement.viewport.y += absoluteRect.y;
    placement.content.x += absoluteRect.x;
    placement.content.y += absoluteRect.y;
    if (placement.viewport.width <= 0.0 || placement.viewport.height <= 0.0) {
        placement.viewport.width = absoluteRect.width;
        placement.viewport.height = absoluteRect.height;
    }
    if (placement.content.width <= 0.0) placement.content.width = placement.viewport.width;
    if (placement.content.height <= 0.0) placement.content.height = placement.viewport.height;
    placement.identifier = blockContainerIdentifier(placement, object.sourceRange(), index);
    return placement;
}

void inheritEnvironment(FrameRenderItem& item, uint32_t foreground, bool hasForeground, const std::shared_ptr<Color>& foregroundColor) {
    if (!item.hasForegroundColor && hasForeground) {
        item.foregroundRGBA = foreground;
        item.hasForegroundColor = true;
    }
    if (!item.foregroundColor && foregroundColor) item.foregroundColor = foregroundColor;
}

bool canMergeCodeGlyphs(const FrameRenderItem& left, const FrameRenderItem& right) {
    return left.type == FrameTypeInline && right.type == FrameTypeInline && left.retainedGlyphRun && right.retainedGlyphRun &&
        left.retainedGlyphRun->direction == TextDirection::LeftToRight && right.retainedGlyphRun->direction == TextDirection::LeftToRight &&
        left.sourceRange.end == right.sourceRange.start && left.decodedTextOffset + left.text.size() == right.decodedTextOffset &&
        left.stableFontId == right.stableFontId && left.fontGeneration == right.fontGeneration && left.fontSize == right.fontSize && left.containsColorGlyphs == right.containsColorGlyphs &&
        left.fontStyle == right.fontStyle && left.semantic == right.semantic && left.codeTokenKind == right.codeTokenKind && left.foregroundRGBA == right.foregroundRGBA &&
        left.hasForegroundColor == right.hasForegroundColor && left.foregroundColor == right.foregroundColor &&
        left.baseline == right.baseline && left.rect.y == right.rect.y && left.rect.height == right.rect.height &&
        std::abs(left.rect.x + left.rect.width - right.rect.x) < 1e-6;
}

void appendCodeGlyphs(GlyphRunPaintContract& target, const GlyphRunPaintContract& next) {
    const size_t glyphOffset = target.glyphs.size();
    const size_t clusterOffset = target.clusters.size();
    const size_t byteOffset = target.text.size();
    const auto previous = target.clusters.back();
    for (auto glyph : next.glyphs) {
        glyph.glyphIndex += glyphOffset;
        glyph.clusterIndex += clusterOffset;
        target.glyphs.push_back(std::move(glyph));
    }
    for (auto cluster : next.clusters) {
        cluster.clusterIndex += clusterOffset;
        cluster.glyphStart += glyphOffset;
        cluster.glyphEnd += glyphOffset;
        cluster.utf8Start += byteOffset;
        cluster.utf8End += byteOffset;
        cluster.utf16Start += previous.utf16End;
        cluster.utf16End += previous.utf16End;
        cluster.scalarStart += previous.scalarEnd;
        cluster.scalarEnd += previous.scalarEnd;
        cluster.graphemeStart += previous.graphemeEnd;
        cluster.graphemeEnd += previous.graphemeEnd;
        target.clusters.push_back(std::move(cluster));
    }
    target.text += next.text;
    target.advanceX += next.advanceX;
    target.advanceY += next.advanceY;
    target.sourceRange.end = next.sourceRange.end;
    target.hasResolvedGlyphIds = target.hasResolvedGlyphIds && next.hasResolvedGlyphIds;
}

enum class ParagraphProjectionResult {
    NotApplicable,
    Projected,
    Rejected
};

ParagraphProjectionResult projectParagraphTransaction(const RenderNode& object, const FrameRect& absoluteRect, const std::string& inheritedStyle, uint32_t foreground, bool hasForeground, const std::shared_ptr<Color>& foregroundColor, const std::string& blockContainerId, int parentFragmentId, int& nextId, int& nextPaintOrder, LayoutProjection& projection, RenderSemantic semantic) {
    const auto* paragraph = dynamic_cast<const ParagraphRenderNode*>(&object);
    if (!object.requiresTransactionLayout()) return ParagraphProjectionResult::NotApplicable;
    if (!object.paragraphTransaction()) {
        projection.publicationOutcome = TextPublicationOutcome::Fallback;
        projection.publicationReceipt.outcome = projection.publicationOutcome;
        return ParagraphProjectionResult::Rejected;
    }
    const auto cached = paragraph ? paragraph->fragmentProjection() : nullptr;
    ParagraphFragmentProjection generated;
    if (!cached) generated = ParagraphFragmentBuilder::build(*object.paragraphTransaction(), object.resolvedEnvironment(), absoluteRect.x, absoluteRect.y);
    const ParagraphFragmentProjection& paragraphProjection = cached ? *cached : generated;
    if (projection.metrics && !cached) projection.metrics->glyphCount += paragraphProjection.glyphCount;
    if (!paragraphProjection.ready()) {
        projection.publicationOutcome = TextPublicationOutcome::Fallback;
        projection.publicationReceipt = paragraphProjection.publicationReceipt;
        projection.publicationReceipt.outcome = projection.publicationOutcome;
        return ParagraphProjectionResult::Rejected;
    }
    projection.documentGeneration = std::max(projection.documentGeneration, paragraphProjection.documentGeneration);
    if (projection.publicationOutcome == TextPublicationOutcome::Committed) {
        projection.publicationOutcome = paragraphProjection.publicationOutcome;
        projection.publicationReceipt = paragraphProjection.publicationReceipt;
    }
    const bool codeLine = object.kind() == RenderNodeKind::Text && semantic == RenderSemantic::CodeBlock;
    FrameRenderItem pending;
    std::shared_ptr<GlyphRunPaintContract> pendingGlyphs;
    const auto flushCode = [&] {
        if (!pendingGlyphs) return;
        pending.retainedGlyphRun = std::move(pendingGlyphs);
        projection.fragments.push_back(std::move(pending));
    };
    for (size_t index = 0; index < paragraphProjection.fragments.size(); ++index) {
        FrameRenderItem local = cached ? paragraphProjection.fragments[index] : std::move(generated.fragments[index]);
        const RenderNode* owner = &object;
        if (local.type == FrameTypeCustomView) {
            owner = paragraph ? paragraph->inlineAttachment(local.stableNodeId) : nullptr;
            if (!owner) {
                projection.publicationOutcome = TextPublicationOutcome::Fallback;
                projection.publicationReceipt.outcome = projection.publicationOutcome;
                return ParagraphProjectionResult::Rejected;
            }
        }
        local.id = -1;
        local.parentId = -1;
        local.paintOrder = 0;
        const FrameRect localRect = local.rect;
        const bool resolvesParagraphRun = !object.textRuns().empty();
        if (projection.metrics && resolvesParagraphRun && local.textRuns.empty()) projection.metrics->avoidedTextRunCount += owner->textRuns().size();
        // Do not copy a whole run list that the offset-based resolver immediately discards.
        FrameRenderItem item = owner->renderLocalItem(absoluteRect, std::move(local), nextId++, nextPaintOrder++, inheritedStyle, !resolvesParagraphRun, semantic);
        if (resolvesParagraphRun) {
            item.textRuns.clear();
            const size_t offset = item.decodedTextOffset;
            const auto& runs = object.textRuns();
            auto run = std::upper_bound(runs.begin(), runs.end(), offset, [](size_t byte, const FrameRenderTextRun& value) { return byte < value.startByte; });
            if (run != runs.begin() && offset < (--run)->endByte) {
                item.styleToken = run->styleToken;
                item.codeTokenKind = run->codeTokenKind;
                item.foregroundRGBA = run->foregroundRGBA;
                item.hasForegroundColor = run->hasForegroundColor;
                if (run->hasForegroundColor) item.foregroundColor.reset();
            }
        }
        if (item.type == FrameTypeCustomView) {
            item.rect = {absoluteRect.x + localRect.x, absoluteRect.y + localRect.y, localRect.width, localRect.height};
            item.accessibilityLabel = owner->text();
        }
        item.parentId = parentFragmentId;
        item.blockContainerId = blockContainerId;
        if (!item.hasForegroundColor) inheritEnvironment(item, foreground, hasForeground, foregroundColor);
        if (codeLine && item.retainedGlyphRun && !item.retainedGlyphRun->clusters.empty()) {
            if (pendingGlyphs && canMergeCodeGlyphs(pending, item)) {
                appendCodeGlyphs(*pendingGlyphs, *item.retainedGlyphRun);
                pending.text += item.text;
                pending.rect.width += item.rect.width;
                pending.sourceRange.end = item.sourceRange.end;
            } else {
                flushCode();
                pending = std::move(item);
                pendingGlyphs = std::make_shared<GlyphRunPaintContract>(*pending.retainedGlyphRun);
            }
        } else {
            flushCode();
            projection.fragments.push_back(std::move(item));
        }
    }
    flushCode();
    return ParagraphProjectionResult::Projected;
}

void collectFragments(const RenderNode& object, const FrameRect& origin, const std::string& inheritedStyle, uint32_t inheritedForeground, bool inheritedHasForeground, const std::shared_ptr<Color>& inheritedForegroundColor, const std::string& inheritedBlockContainerId, int parentFragmentId, int& nextId, int& nextPaintOrder, LayoutProjection& projection, RenderSemantic inheritedSemantic = RenderSemantic::None) {
    const FrameRect absoluteRect = {origin.x + object.rect().x, origin.y + object.rect().y, object.rect().width, object.rect().height};
    if (object.headingLevel() > 0) {
        DocumentHeading heading;
        heading.level = object.headingLevel();
        heading.sourceRange = object.sourceRange();
        heading.rect = absoluteRect;
        const auto* paragraph = dynamic_cast<const ParagraphRenderNode*>(&object);
        if (paragraph) for (const auto& item : paragraph->inlineItems()) {
            if (item.isAttachment()) {
                const auto alt = item.metadata.find("alt");
                if (alt != item.metadata.end()) heading.title += alt->second;
            } else if (item.type == InlineItemType::SoftBreak || item.type == InlineItemType::HardBreak) heading.title += ' ';
            else if (item.type != InlineItemType::Penalty) heading.title += item.text;
        }
        else heading.title = object.text();
        projection.headings.push_back(std::move(heading));
    }
    const std::string style = resolvedStyleToken(object.styleToken(), inheritedStyle);
    const RenderSemantic semantic = object.semantic() == RenderSemantic::None ? inheritedSemantic : object.semantic();
    const uint32_t foreground = object.hasForegroundColor() ? object.foregroundRGBA() : inheritedForeground;
    const bool hasForeground = object.hasForegroundColor() || inheritedHasForeground;
    const std::shared_ptr<Color> objectForeground = object.foregroundColor() ? object.foregroundColor() : object.resolvedForegroundColor();
    const std::shared_ptr<Color> foregroundColor = objectForeground ? objectForeground : inheritedForegroundColor;
    std::string blockContainerId = inheritedBlockContainerId;
    if (object.blockContainerPlacement()) {
        BlockContainerPlacement placement = absoluteBlockContainerPlacement(object, absoluteRect, projection.blockContainerPlacements.size());
        blockContainerId = placement.identifier;
        projection.blockContainerPlacements.push_back(std::move(placement));
    }

    const DiagnosticTimer paragraphTimer(projection.metrics && object.requiresTransactionLayout());
    const ParagraphProjectionResult paragraphResult = projectParagraphTransaction(object, absoluteRect, inheritedStyle, foreground, hasForeground, foregroundColor, blockContainerId, parentFragmentId, nextId, nextPaintOrder, projection, semantic);
    if (projection.metrics && paragraphResult != ParagraphProjectionResult::NotApplicable) {
        const auto* paragraph = dynamic_cast<const ParagraphRenderNode*>(&object);
        if (!paragraph || !paragraph->fragmentProjection()) ++projection.metrics->paragraphCount;
        projection.metrics->paragraphProjectionNanoseconds += paragraphTimer.elapsedNanoseconds();
    }
    if (paragraphResult != ParagraphProjectionResult::NotApplicable) return;

    int objectFragmentId = parentFragmentId;
    if (object.localRenderItems().empty()) {
        FrameRenderItem item = object.renderItem(absoluteRect, nextId++, nextPaintOrder++, inheritedStyle, semantic);
        item.parentId = parentFragmentId;
        item.blockContainerId = blockContainerId;
        inheritEnvironment(item, foreground, hasForeground, foregroundColor);
        objectFragmentId = item.id;
        projection.fragments.push_back(std::move(item));
    } else {
        for (const FrameRenderItem& local : object.localRenderItems()) {
            FrameRenderItem item = object.renderLocalItem(absoluteRect, local, nextId++, nextPaintOrder++, inheritedStyle, true, semantic);
            item.parentId = parentFragmentId;
            item.blockContainerId = blockContainerId;
            inheritEnvironment(item, foreground, hasForeground, foregroundColor);
            if (objectFragmentId == parentFragmentId) objectFragmentId = item.id;
            projection.fragments.push_back(std::move(item));
        }
    }
    for (const auto& child : object.children()) {
        if (child) collectFragments(*child, absoluteRect, style, foreground, hasForeground, foregroundColor, blockContainerId, objectFragmentId, nextId, nextPaintOrder, projection, semantic);
    }
}

void collectNodes(const RenderNode& object, std::vector<LayoutNodeRecord>& nodes) {
    LayoutNodeRecord node;
    node.nodeId = object.nodeId();
    node.parentNodeId = object.parentNodeId();
    node.stableNodeId = object.stableNodeId();
    node.sourceRange = object.sourceRange();
    node.interaction = object.interaction();
    nodes.push_back(std::move(node));
    for (const auto& child : object.children()) {
        if (child) collectNodes(*child, nodes);
    }
}

std::string headingIdentifier(const std::string& title) {
    std::string result;
    bool separator = false;
    for (const auto& point : decodeUtf8(normalizeUtf8(title, UnicodeNormalizationForm::NFC))) {
        const auto category = unicodeCategory(point.value);
        if (point.value == ' ' || point.value == '\t' || point.value == '\n' || (!category.empty() && category[0] == 'Z')) {
            separator = !result.empty();
            continue;
        }
        if (!point.valid || category.empty() || (category[0] != 'L' && category[0] != 'N' && category[0] != 'M' && point.value != '-' && point.value != '_')) continue;
        if (separator) { result += '-'; separator = false; }
        appendUtf8(point.value >= 'A' && point.value <= 'Z' ? point.value + ('a' - 'A') : point.value, result);
    }
    return result.empty() ? "section" : result;
}

} // namespace

std::unordered_map<std::string, uint64_t> RenderBuildMetrics::values() const {
#if MARKLINE_DEBUG_DIAGNOSTICS
    return {
        {"paragraphProjectionNanoseconds", paragraphProjectionNanoseconds}, {"headingResolutionNanoseconds", headingResolutionNanoseconds},
        {"nodeCollectionNanoseconds", nodeCollectionNanoseconds}, {"nodeLookupNanoseconds", nodeLookupNanoseconds}, {"interactionRegionNanoseconds", interactionRegionNanoseconds},
        {"commandBuildNanoseconds", commandBuildNanoseconds}, {"planValidationNanoseconds", planValidationNanoseconds}, {"planFreezeNanoseconds", planFreezeNanoseconds},
        {"blockContainerSplitNanoseconds", blockContainerSplitNanoseconds}, {"publicationSwapNanoseconds", publicationSwapNanoseconds}, {"sourceCopyNanoseconds", sourceCopyNanoseconds},
        {"paragraphCount", paragraphCount}, {"reusedParagraphCount", reusedParagraphCount}, {"reusedFragmentCount", reusedFragmentCount}, {"reusedGlyphCount", reusedGlyphCount},
        {"fragmentCount", fragmentCount}, {"glyphCount", glyphCount}, {"nodeCount", nodeCount},
        {"interactionRegionCount", interactionRegionCount}, {"commandCount", commandCount}, {"blockContainerCount", blockContainerCount}, {"copiedCommandCount", copiedCommandCount}, {"avoidedTextRunCount", avoidedTextRunCount}
    };
#else
    return {};
#endif
}

std::shared_ptr<const RenderSnapshot> RenderSnapshot::build(const RenderNode& root, BuildProfile* profile) {
    if (profile) *profile = BuildProfile();
#if !MARKLINE_DEBUG_DIAGNOSTICS
    profile = nullptr;
#endif
    const DiagnosticTimer projectionTimer;
    std::shared_ptr<RenderSnapshot> snapshot(new RenderSnapshot());
    LayoutProjection projection;
    projection.metrics = profile ? &profile->metrics : nullptr;
    int nextId = 0;
    int nextPaintOrder = 0;
    collectFragments(root, {0.0, 0.0, 0.0, 0.0}, std::string(), 0, false, std::shared_ptr<Color>(), std::string(), -1, nextId, nextPaintOrder, projection);
    snapshot->fragments_ = std::move(projection.fragments);
    snapshot->blockContainerPlacements_ = std::move(projection.blockContainerPlacements);
    snapshot->headings_ = std::move(projection.headings);
    const DiagnosticTimer headingTimer;
    std::unordered_set<std::string> headingIds;
    std::unordered_map<std::string, size_t> headingSuffixes;
    for (auto& heading : snapshot->headings_) {
        const std::string base = headingIdentifier(heading.title);
        heading.identifier = base;
        auto& suffix = headingSuffixes[base];
        while (!headingIds.insert(heading.identifier).second) heading.identifier = base + "-" + std::to_string(++suffix);
    }
    if (profile) {
        profile->metrics.headingResolutionNanoseconds = headingTimer.elapsedNanoseconds();
        profile->metrics.fragmentCount = snapshot->fragments_.size();
    }
    snapshot->layoutWidth_ = root.rect().width;
    snapshot->layoutHeight_ = root.rect().height;
    snapshot->documentGeneration_ = projection.documentGeneration;
    snapshot->publicationOutcome_ = projection.publicationOutcome;
    snapshot->publicationReceipt_ = projection.publicationReceipt;
    if (profile) profile->fragmentProjectionNanoseconds = projectionTimer.elapsedNanoseconds();
    const DiagnosticTimer indexTimer;
    collectNodes(root, snapshot->nodes_);
    if (profile) {
        profile->metrics.nodeCollectionNanoseconds = indexTimer.elapsedNanoseconds();
        profile->metrics.nodeCount = snapshot->nodes_.size();
    }
    const DiagnosticTimer lookupTimer;
    for (size_t index = 0; index < snapshot->nodes_.size(); ++index) {
        const LayoutNodeRecord& node = snapshot->nodes_[index];
        snapshot->nodeIndex_[node.nodeId] = index;
        if (node.interaction.active() && !node.interaction.ownerId().empty()) {
            snapshot->interactionOwnerIndex_.emplace(node.interaction.ownerId(), node.nodeId);
        }
    }
    if (profile) profile->metrics.nodeLookupNanoseconds = lookupTimer.elapsedNanoseconds();
    const DiagnosticTimer regionTimer;
    snapshot->buildInteractionIndex();
    if (profile) {
        profile->metrics.interactionRegionNanoseconds = regionTimer.elapsedNanoseconds();
        profile->metrics.interactionRegionCount = snapshot->interactionRegions_.size();
    }
    if (profile) profile->interactionIndexNanoseconds = indexTimer.elapsedNanoseconds();
    return snapshot;
}

bool RenderSnapshot::containsPoint(const FrameRect& rect, double x, double y) {
    return rect.width > 0.0 && rect.height > 0.0 && x >= rect.x && x <= rect.x + rect.width && y >= rect.y && y <= rect.y + rect.height;
}

bool RenderSnapshot::rangesOverlap(SourceRange left, SourceRange right) {
    return left.isValid() && right.isValid() && left.start < right.end && right.start < left.end;
}

int RenderSnapshot::nearestInteractionAncestor(int nodeId) const {
    int current = nodeId;
    while (current >= 0) {
        const auto found = nodeIndex_.find(current);
        if (found == nodeIndex_.end()) return -1;
        const LayoutNodeRecord& node = nodes_[found->second];
        if (node.interaction.active()) return node.nodeId;
        current = node.parentNodeId;
    }
    return -1;
}

int RenderSnapshot::matchingInteractionTarget(const FrameRenderItem& fragment) const {
    const std::string& ownerId = fragment.interactionOwnerId;
    if (!ownerId.empty()) {
        const auto owner = interactionOwnerIndex_.find(ownerId);
        if (owner != interactionOwnerIndex_.end()) return owner->second;
    }
    return nearestInteractionAncestor(fragment.nodeId);
}

EventTarget RenderSnapshot::eventTarget(int nodeId, const FrameRenderItem* fragment) const {
    const auto found = nodeIndex_.find(nodeId);
    if (found == nodeIndex_.end()) return EventTarget();
    const LayoutNodeRecord& node = nodes_[found->second];
    if (!node.interaction.active()) return EventTarget();
    SourceRange sourceRange = node.interaction.sourceRange();
    if (!sourceRange.isValid()) sourceRange = node.sourceRange;
    std::string label;
    const auto storedLabel = targetLabels_.find(nodeId);
    if (storedLabel != targetLabels_.end()) label = storedLabel->second;
    if (label.empty() && fragment) label = !fragment->accessibilityLabel.empty() ? fragment->accessibilityLabel : fragment->text;
    return EventTarget(node.nodeId, node.parentNodeId, node.interaction.role(), sourceRange, node.interaction.url(), label, node.interaction.taskMark());
}

EventPath RenderSnapshot::eventPath(int nodeId) const {
    std::vector<int> path;
    int current = nodeId;
    while (current >= 0) {
        const auto found = nodeIndex_.find(current);
        if (found == nodeIndex_.end()) break;
        path.push_back(current);
        current = nodes_[found->second].parentNodeId;
    }
    std::reverse(path.begin(), path.end());
    return EventPath(std::move(path));
}

void RenderSnapshot::buildInteractionIndex() {
    interactionRegions_.clear();
    targetLabels_.clear();
    interactionRegions_.reserve(fragments_.size());
    for (size_t fragmentIndex = 0; fragmentIndex < fragments_.size(); ++fragmentIndex) {
        FrameRenderItem& fragment = fragments_[fragmentIndex];
        const int targetNodeId = matchingInteractionTarget(fragment);
        fragment.interactionTargetId = targetNodeId;
        if (targetNodeId < 0 || fragment.rect.width <= 0.0 || fragment.rect.height <= 0.0) continue;
        const auto targetNode = nodeIndex_.find(targetNodeId);
        if (targetNode == nodeIndex_.end()) continue;
        const LayoutNodeRecord& node = nodes_[targetNode->second];
        const InteractionSpec& interaction = node.interaction;
        const SourceRange sourceRange = interaction.sourceRange().isValid() ? interaction.sourceRange() : node.sourceRange;
        if (!interaction.active() || !sourceRange.isValid()) continue;
        if (fragment.interactionOwnerId.empty()) fragment.interactionOwnerId = interaction.ownerId();
        if (fragment.role == HitRegionRoleNone) {
            fragment.role = interaction.role();
            fragment.url = interaction.url();
            fragment.taskMark = interaction.taskMark();
        }
        InteractionRegion region;
        region.targetNodeId = targetNodeId;
        region.rect = fragment.rect;
        region.sourceRange = fragment.sourceRange;
        region.paintOrder = fragment.paintOrder;
        region.fragmentIndex = fragmentIndex;
        interactionRegions_.push_back(region);

        const std::string& fragmentLabel = fragment.accessibilityLabel.empty() ? fragment.text : fragment.accessibilityLabel;
        std::string& targetLabel = targetLabels_[targetNodeId];
        if (!fragmentLabel.empty()) targetLabel += fragmentLabel;
    }
    std::stable_sort(interactionRegions_.begin(), interactionRegions_.end(), [](const InteractionRegion& left, const InteractionRegion& right) {
        return left.paintOrder < right.paintOrder;
    });
}

HitTestResult RenderSnapshot::hitTest(double x, double y) const {
    HitTestResult result;
    for (auto item = fragments_.rbegin(); item != fragments_.rend(); ++item) {
        if (!containsPoint(item->rect, x, y)) continue;
        result.hit = true;
        result.raw = *item;
        break;
    }
    for (auto region = interactionRegions_.rbegin(); region != interactionRegions_.rend(); ++region) {
        if (!containsPoint(region->rect, x, y)) continue;
        const FrameRenderItem* fragment = region->fragmentIndex < fragments_.size() ? &fragments_[region->fragmentIndex] : nullptr;
        result.target = eventTarget(region->targetNodeId, fragment);
        result.path = eventPath(region->targetNodeId);
        result.hasTarget = result.target.valid();
        if (result.hasTarget) break;
    }
    return result;
}

bool RenderSnapshot::targetForIdentifier(int targetIdentifier, EventTarget& target, EventPath& path) const {
    target = eventTarget(targetIdentifier);
    if (!target.valid()) return false;
    path = eventPath(targetIdentifier);
    return true;
}

SourceRange RenderSnapshot::sourceRangeAt(double x, double y) const {
    const HitTestResult hit = hitTest(x, y);
    return hit.hit ? hit.raw.sourceRange : SourceRange();
}

std::vector<FrameRenderItem> RenderSnapshot::fragmentsInSourceRange(SourceRange sourceRange) const {
    std::vector<FrameRenderItem> result;
    for (const FrameRenderItem& fragment : fragments_) {
        if (rangesOverlap(fragment.sourceRange, sourceRange)) result.push_back(fragment);
    }
    return result;
}

} // namespace md
