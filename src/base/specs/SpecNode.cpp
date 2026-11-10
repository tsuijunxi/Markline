//
//  SpecNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "SpecNode.h"
#include "RenderNode.h"

namespace md {

std::unique_ptr<RenderNode> SpecNode::buildRenderNode(const RenderNodeMetadata&) const {
    return {};
}

RenderNodeMetadata SpecNode::renderMetadata(const RenderNodeMetadata& overrides) const {
    return {overrides.sourceRange.isValid() ? overrides.sourceRange : sourceRange,
        overrides.stableNodeId.empty() ? stableNodeId : overrides.stableNodeId,
        overrides.interaction.active() ? overrides.interaction : interaction};
}
}
