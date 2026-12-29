// Test-only, single-threaded probe. Sample while the UI publication and the
// incoming build are both alive. Never retain an old tree to take a sample.
#pragma once

#include "BlockContainerMountSpec.h"
#include "RenderDocument.h"
#include <unordered_set>

namespace md {
class RenderStorageAudit {
    std::vector<std::weak_ptr<const RenderSnapshot>> snapshots_;
    std::vector<std::weak_ptr<const RenderNode>> roots_;
    template<class T>
    static void observe(std::vector<std::weak_ptr<const T>>& live, const std::shared_ptr<const T>& value) {
        live.erase(std::remove_if(live.begin(), live.end(),
            [](const std::weak_ptr<const T>& p) { return p.expired(); }), live.end());
        if (!value) return;
        for (const auto& p : live) if (p.lock() == value) return;
        live.emplace_back(value);
    }
public:
    // Count the occupied records once by address. Excludes capacity, nested
    // strings, glyphs, allocator overhead and platform resources. Not PSS.
    struct Sample {
        size_t liveSnapshots = 0, liveLayoutRoots = 0;
        size_t fragmentBytes = 0, commandBytes = 0, sharedBytes = 0;
    };
    Sample sample(const std::shared_ptr<RenderDocument>& incoming,
                  const std::shared_ptr<RenderDocument>& displayed = {}) {
        Sample result;
        std::unordered_set<const FrameRenderItem*> items;
        std::unordered_set<const FrameRenderCommand*> commands;
        auto collect = [&](const RenderPlan& plan) {
            for (size_t i = 0; i < plan.commands.size(); ++i)
                if (!commands.insert(&plan.commands.publishedAt(i)).second)
                    result.sharedBytes += sizeof(FrameRenderCommand);
        };
        observe(snapshots_, {});
        observe(roots_, {});
        for (const auto& doc : {incoming, displayed}) {
            if (!doc) continue;
            const auto publication = doc->presentationSnapshot();
            if (!publication || !publication->tree) continue;
            const auto& tree = publication->tree;
            observe(roots_, tree->layoutRoot());
            observe(snapshots_, tree->renderSnapshot());
            if (tree->renderSnapshot()) for (const auto& item : tree->renderSnapshot()->fragments())
                if (!items.insert(&item).second) result.sharedBytes += sizeof(FrameRenderItem);
            if (publication->blockContainers) {
                collect(publication->blockContainers->mainPlan);
                for (const auto& block : publication->blockContainers->containers) {
                    collect(block.renderPlan);
                    collect(block.pinnedPlan);
                }
            } else if (publication->plan) collect(*publication->plan);
        }
        result.liveSnapshots = snapshots_.size();
        result.liveLayoutRoots = roots_.size();
        result.fragmentBytes = items.size() * sizeof(FrameRenderItem);
        result.commandBytes = commands.size() * sizeof(FrameRenderCommand);
        return result;
    }
};
} // namespace md
