//
//  RenderTree.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "RenderSnapshot.h"
#include <memory>
#include <cstdint>
#include <vector>

namespace md { class RenderNode; struct RenderPlan; }
namespace md {

class RenderTree {
public:
    struct BuildProfile final {
#if defined(DEBUG) && DEBUG
        uint64_t nodeIdentityNanoseconds = 0;
        uint64_t fragmentProjectionNanoseconds = 0;
        uint64_t interactionIndexNanoseconds = 0;
#endif
        RenderBuildMetrics metrics;
    };

    static std::shared_ptr<const RenderTree> build(std::unique_ptr<RenderNode> root, BuildProfile* profile = nullptr, const RenderTree* previous = nullptr);

    // Display-only publications have a snapshot but no reusable layout root.
    const std::shared_ptr<const RenderNode>& layoutRoot() const { return root_; }
    const std::shared_ptr<const RenderSnapshot>& renderSnapshot() const { return renderSnapshot_; }
    const SnapshotBlocks<FrameRenderItem>& queryIndex() const { return renderSnapshot_->fragments(); }
    const FrameRenderItem* fragment(int fragmentId) const;

    std::vector<FrameRenderItem> collectRenderItems() const;

    std::vector<FrameRenderItem> collectRenderItemsInSourceRange(SourceRange sourceRange) const;

    HitTestResult hitTest(double x, double y) const;
    RenderPlan buildRenderPlan() const;

    SourceRange sourceRangeAt(double x, double y) const;

private:
    friend class RenderDocument;
    explicit RenderTree(const std::shared_ptr<const RenderSnapshot>& snapshot) : renderSnapshot_(snapshot) {}
    RenderTree(std::shared_ptr<const RenderNode> root, BuildProfile* profile, const RenderTree* previous, size_t nodeCount);

    std::shared_ptr<const RenderNode> root_;
    std::shared_ptr<const RenderSnapshot> renderSnapshot_;
};

}
