//
//  RenderTree.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "RenderTree.h"
#include "DiagnosticTimer.h"
#include "RenderPlan.h"

#include "RenderNode.h"
#include "ParagraphRenderNode.h"
#include "ParagraphFragmentBuilder.h"

#include <algorithm>
#include <string>
#include <unordered_set>
#include <utility>

namespace md {
namespace {

void assignNodeIdentities(RenderNode& object, int parentNodeId, const std::string& parentStableId, size_t siblingIndex, std::unordered_set<std::string>& usedStableIds, int& nextNodeId) {
    const int nodeId = nextNodeId++;
    object.setNodeIdentity(nodeId, parentNodeId);
    if (object.stableNodeId().empty() || !usedStableIds.insert(object.stableNodeId()).second) {
        std::string stableId = parentStableId.empty() ? "render-root" : parentStableId + "/render-" + std::to_string(siblingIndex);
        if (!usedStableIds.insert(stableId).second) {
            stableId += "-" + std::to_string(nodeId);
            usedStableIds.insert(stableId);
        }
        object.setStableNodeId(std::move(stableId));
    }
    const auto& stableId = object.stableNodeId();
    for (size_t childIndex = 0; childIndex < object.children().size(); ++childIndex) {
        const auto& child = object.children()[childIndex];
        if (child) assignNodeIdentities(*child, nodeId, stableId, childIndex, usedStableIds, nextNodeId);
    }
}

void prepareParagraphProjections(RenderNode& node, double x, double y, bool retained, RenderBuildMetrics& metrics) {
    x += node.rect().x;
    y += node.rect().y;
    retained = retained || node.reusesCommittedLayout();
    auto* paragraph = dynamic_cast<ParagraphRenderNode*>(&node);
    if (paragraph && paragraph->paragraphTransaction() && paragraph->supportsStructuralReuse()) {
        const DiagnosticTimer timer;
        const bool reused = paragraph->prepareFragmentProjection(x, y, retained);
#if defined(DEBUG) && DEBUG
        metrics.paragraphProjectionNanoseconds += timer.elapsedNanoseconds();
        const auto& projection = paragraph->fragmentProjection();
        if (reused) {
            ++metrics.reusedParagraphCount;
            metrics.reusedFragmentCount += projection->fragments.size();
            metrics.reusedGlyphCount += projection->glyphCount;
        } else {
            ++metrics.paragraphCount;
            metrics.glyphCount += projection->glyphCount;
        }
#endif
        (void)reused;
    }
    for (const auto& child : node.children()) if (child) prepareParagraphProjections(*child, x, y, retained, metrics);
}

} // namespace

RenderTree::RenderTree(std::shared_ptr<const RenderNode> root, BuildProfile* profile, const RenderTree* previous, size_t nodeCount) : root_(std::move(root)) {
    if (!root_) return;
    RenderSnapshot::BuildProfile snapshotProfile;
    renderSnapshot_ = RenderSnapshot::build(*root_, profile ? &snapshotProfile : nullptr, previous ? previous->renderSnapshot().get() : nullptr, nodeCount);
#if defined(DEBUG) && DEBUG
    if (profile) {
        profile->fragmentProjectionNanoseconds = snapshotProfile.fragmentProjectionNanoseconds;
        profile->interactionIndexNanoseconds = snapshotProfile.interactionIndexNanoseconds;
        profile->metrics = snapshotProfile.metrics;
    }
#endif
}

std::shared_ptr<const RenderTree> RenderTree::build(std::unique_ptr<RenderNode> root, BuildProfile* profile, const RenderTree* previous) {
    if (profile) *profile = BuildProfile();
#if !defined(DEBUG) || !DEBUG
    profile = nullptr;
#endif
    if (!root) return {};
    const DiagnosticTimer identityTimer;
    int nextNodeId = 0;
    {
        std::unordered_set<std::string> usedStableIds;
        assignNodeIdentities(*root, -1, std::string(), 0, usedStableIds, nextNodeId);
    }
#if defined(DEBUG) && DEBUG
    if (profile) profile->nodeIdentityNanoseconds = identityTimer.elapsedNanoseconds();
#endif
    RenderBuildMetrics projectionMetrics;
    const DiagnosticTimer projectionTimer;
    prepareParagraphProjections(*root, 0, 0, false, projectionMetrics);
    const auto preparationNanoseconds = projectionTimer.elapsedNanoseconds();
    std::shared_ptr<const RenderNode> sharedRoot(std::move(root));
    auto tree = std::shared_ptr<const RenderTree>(new RenderTree(std::move(sharedRoot), profile, previous, static_cast<size_t>(nextNodeId)));
#if defined(DEBUG) && DEBUG
    if (profile) {
        profile->fragmentProjectionNanoseconds += preparationNanoseconds;
        profile->metrics.paragraphProjectionNanoseconds += projectionMetrics.paragraphProjectionNanoseconds;
        profile->metrics.paragraphCount += projectionMetrics.paragraphCount;
        profile->metrics.glyphCount += projectionMetrics.glyphCount;
        profile->metrics.reusedParagraphCount = projectionMetrics.reusedParagraphCount;
        profile->metrics.reusedFragmentCount = projectionMetrics.reusedFragmentCount;
        profile->metrics.reusedGlyphCount = projectionMetrics.reusedGlyphCount;
    }
#endif
    return tree;
}

std::vector<FrameRenderItem> RenderTree::collectRenderItems() const {
    return renderSnapshot_ ? renderSnapshot_->fragments() : std::vector<FrameRenderItem>();
}

const FrameRenderItem* RenderTree::fragment(int fragmentId) const {
    if (!renderSnapshot_) return nullptr;
    const std::vector<FrameRenderItem>& fragments = renderSnapshot_->fragments();
    const auto found = std::find_if(fragments.begin(), fragments.end(), [fragmentId](const FrameRenderItem& item) {
        return item.id == fragmentId;
    });
    return found == fragments.end() ? nullptr : &*found;
}

std::vector<FrameRenderItem> RenderTree::collectRenderItemsInSourceRange(SourceRange sourceRange) const {
    return renderSnapshot_ ? renderSnapshot_->fragmentsInSourceRange(sourceRange) : std::vector<FrameRenderItem>();
}

HitTestResult RenderTree::hitTest(double x, double y) const {
    return renderSnapshot_ ? renderSnapshot_->hitTest(x, y) : HitTestResult();
}

SourceRange RenderTree::sourceRangeAt(double x, double y) const {
    return renderSnapshot_ ? renderSnapshot_->sourceRangeAt(x, y) : SourceRange();
}

RenderPlan RenderTree::buildRenderPlan() const {
    return RenderPlanBuilder::build(*this);
}

} // namespace md
