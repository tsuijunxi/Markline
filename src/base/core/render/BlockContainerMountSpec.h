//
//  BlockContainerMountSpec.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "BlockViewport.h"
#include "RenderPlan.h"

#include <string>
#include <vector>
#include <memory>

namespace md {

enum class BlockPaintLayer { Complete = 0, Background = 1, Foreground = 2 };

struct BlockContainerMountSpec {
    BlockContainerKind kind = BlockContainerKind::CodeBlock;
    FrameRect frame = {0, 0, 0, 0};
    BlockViewport viewport;
    std::string identifier;
    double pinnedLeadingWidth = 0.0;
    double headerHeight = 0.0;
    bool showsCodeLanguage = false;
    bool showsCodeCopyButton = false;
    std::string codeLanguage;
    std::shared_ptr<const std::string> codeTextStorage;
    const std::string& codeText() const {
        static const std::string empty;
        return codeTextStorage ? *codeTextStorage : empty;
    }

    bool ready() const;
};

struct BlockContainerRenderPlan {
    BlockContainerMountSpec spec;
    RenderPlan renderPlan;
    RenderPlan pinnedPlan;
};

struct BlockContainerRenderPlanSplit {
    RenderPlan mainPlan;
    std::vector<BlockContainerRenderPlan> containers;
};

class BlockContainerMountTarget {
public:
    virtual ~BlockContainerMountTarget() = default;
    virtual void beginMount(size_t hostCount) = 0;
    virtual void mountContainer(size_t index, const BlockContainerMountSpec& spec, const std::shared_ptr<const RenderPlan>& renderPlan, const std::shared_ptr<const RenderPlan>& pinnedPlan) = 0;
    virtual void endMount() = 0;
};

class BlockContainerPlanner final {
    friend class RenderDocument;
    static RenderPlan playbackLayerImpl(const RenderPlan& plan, BlockPaintLayer layer, bool frozen);
public:
    static BlockContainerRenderPlanSplit split(const RenderPlan& plan);
    // Build only native host plans, or return null to use the general split path.
    static std::shared_ptr<const BlockContainerRenderPlanSplit> buildSplit(const RenderPlan& metadata, const BlockContainerRenderPlanSplit* previous = nullptr);
    // Shares retained glyph/text payloads; call once when a block begins playback.
    static RenderPlan playbackLayer(const RenderPlan& plan, BlockPaintLayer layer);
};

}
