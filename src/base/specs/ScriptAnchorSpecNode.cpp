//
//  ScriptAnchorSpecNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ScriptAnchorSpecNode.h"
#include "LeafRenderNode.h"

namespace md {

ScriptAnchorSpecNode::ScriptAnchorSpecNode() = default;

std::shared_ptr<ScriptAnchorSpecNode> ScriptAnchorSpecNode::get() {
    return std::make_shared<ScriptAnchorSpecNode>();
}

std::unique_ptr<RenderNode> ScriptAnchorSpecNode::buildRenderNode(const RenderNodeMetadata& overrides) const {
    return std::make_unique<LeafRenderNode>(IntrinsicSize{}, RenderNodeKind::Leaf, renderMetadata(overrides));
}

} // namespace md
