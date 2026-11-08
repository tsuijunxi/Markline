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
