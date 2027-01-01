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
#include "CodeBlockRenderNode.h"
#include "ParagraphRenderNode.h"
#include "ParagraphFragmentBuilder.h"

#include <algorithm>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace md {
namespace {

// Only needed during this traversal. Nodes own their final IDs and outlive
// the index. Borrowing them avoids allocating and freeing a string and a set
// node per layout object for every streamed revision.
class StableIdIndex final {
public:
    explicit StableIdIndex(size_t hint) {
        // Replacing a large document with a small one must not reserve an
        // arbitrarily large scratch table based only on the previous tree.
        hint = std::min<size_t>(hint, 4096);
        size_t capacity = 16;
        while (capacity / 2 < hint) capacity *= 2;
        slots_.resize(capacity);
    }

    bool contains(const std::string& id) const {
        const size_t mask = slots_.size() - 1;
        size_t i = std::hash<std::string>{}(id) & mask;
        while (slots_[i]) {
            if (*slots_[i] == id) return true;
            i = (i + 1) & mask;
        }
        return false;
    }

    bool insert(const std::string& id) {
        if (size_ >= slots_.size() / 2) {
            std::vector<const std::string*> larger(slots_.size() * 2);
            for (auto* entry : slots_) if (entry) place(larger, *entry);
            slots_.swap(larger);
        }
        if (!place(slots_, id)) return false;
        ++size_;
        return true;
    }

private:
    static bool place(std::vector<const std::string*>& slots, const std::string& id) {
        const size_t mask = slots.size() - 1;
        size_t i = std::hash<std::string>{}(id) & mask;
        while (slots[i]) {
            if (*slots[i] == id) return false;
            i = (i + 1) & mask;
        }
        slots[i] = &id;
        return true;
    }

    std::vector<const std::string*> slots_;
    size_t size_ = 0;
};

void assignNodeIdentities(RenderNode& object, int parentNodeId, const std::string& parentStableId, size_t siblingIndex, StableIdIndex& usedStableIds, int& nextNodeId) {
    const int nodeId = nextNodeId++;
    object.setNodeIdentity(nodeId, parentNodeId);
    if (object.stableNodeId().empty() || !usedStableIds.insert(object.stableNodeId())) {
        std::string stableId = parentStableId.empty() ? "render-root" : parentStableId + "/render-" + std::to_string(siblingIndex);
        object.setStableNodeId(std::move(stableId));
        if (!usedStableIds.insert(object.stableNodeId())) {
            object.setStableNodeId(object.stableNodeId() + "-" + std::to_string(nodeId));
            usedStableIds.insert(object.stableNodeId());
        }
    }
    // A clone can keep the old preorder IDs only at its original location.
    // A changed sibling or an ID collision requires independent descendants.
    if (const auto records = object.frozenRecords()) {
        const auto& first = records->front();
        if (object.originalBlockPosition() && first.nodeId == nodeId && first.parentNodeId == parentNodeId &&
            first.stableNodeId == object.stableNodeId() &&
            std::none_of(records->begin() + 1, records->end(), [&](const LayoutNodeRecord& record) {
                return usedStableIds.contains(record.stableNodeId);
            })) {
            for (size_t i = 1; i < records->size(); ++i) usedStableIds.insert((*records)[i].stableNodeId);
            nextNodeId += static_cast<int>(records->size() - 1);
            return;
        }
        object.detachBlock();
    }
    const auto& stableId = object.stableNodeId();
    if (object.kind() == RenderNodeKind::CodeBlock) {
        const auto lines = static_cast<const RenderNode&>(object).children();
        const auto prefix = lines.prefix();
        if (prefix) {
            bool valid = true;
            for (size_t i = 0; i < prefix; ++i) {
                if (lines[i]->parentNodeId() != nodeId || lines[i]->nodeId() != nextNodeId + static_cast<int>(i) ||
                    usedStableIds.contains(lines[i]->stableNodeId())) { valid = false; break; }
            }
            if (valid) {
                for (size_t i = 0; i < prefix; ++i) usedStableIds.insert(lines[i]->stableNodeId());
                nextNodeId += static_cast<int>(prefix);
                const auto& tail = static_cast<CodeBlockRenderNode&>(object).pendingLines();
                for (size_t i = 0; i < tail.size(); ++i)
                    assignNodeIdentities(*tail[i], nodeId, stableId, prefix + i, usedStableIds, nextNodeId);
                return;
            }
            object.detachBlock();
        }
    }
    for (size_t childIndex = 0; childIndex < object.editChildren().size(); ++childIndex) {
        const auto& child = object.editChildren()[childIndex];
        if (child) assignNodeIdentities(*child, nodeId, stableId, childIndex, usedStableIds, nextNodeId);
    }
}

void prepareParagraphProjections(RenderNode& node, double x, double y, bool retained, RenderBuildMetrics& metrics) {
    if (node.hasFrozenBlock() || (node.kind() == RenderNodeKind::CodeBlock &&
        static_cast<const RenderNode&>(node).children().prefix())) return;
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
    for (const auto& child : node.editChildren()) if (child) prepareParagraphProjections(*child, x, y, retained, metrics);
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
        StableIdIndex usedStableIds(previous && previous->renderSnapshot_ ? previous->renderSnapshot_->nodes().size() : 0);
        assignNodeIdentities(*root, -1, std::string(), 0, usedStableIds, nextNodeId);
    }
#if defined(DEBUG) && DEBUG
    if (profile) profile->nodeIdentityNanoseconds = identityTimer.elapsedNanoseconds();
#endif
    RenderBuildMetrics projectionMetrics;
    const DiagnosticTimer projectionTimer;
    prepareParagraphProjections(*root, 0, 0, false, projectionMetrics);
    if (root->kind() == RenderNodeKind::Document && root->hasResolvedEnvironment() &&
        root->resolvedEnvironment().reusableSourcePrefixEnd >= 0) {
        for (const auto& child : root->editChildren()) if (child) child->freezeBlock();
    }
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
    if (!renderSnapshot_) return {};
    const auto& items = renderSnapshot_->fragments();
    return {items.begin(), items.end()};
}

const FrameRenderItem* RenderTree::fragment(int fragmentId) const {
    if (!renderSnapshot_) return nullptr;
    const auto& fragments = renderSnapshot_->fragments();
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
