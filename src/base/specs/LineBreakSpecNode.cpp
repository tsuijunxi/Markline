//
//  LineBreakSpecNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "LineBreakSpecNode.h"
#include "LeafRenderNode.h"

namespace md {

std::shared_ptr<LineBreakSpecNode> LineBreakSpecNode::get() {
    return std::make_shared<LineBreakSpecNode>();
}

std::unique_ptr<RenderNode> LineBreakSpecNode::buildRenderNode(const RenderNodeMetadata& overrides) const {
    std::unique_ptr<LeafRenderNode> object = std::make_unique<LeafRenderNode>(IntrinsicSize{0.0, 0.0, 18.0}, RenderNodeKind::Text, renderMetadata(overrides));
#if defined(DEBUG) && DEBUG
    object->setStyleToken("line-break");
#endif
    object->setSemantic(RenderSemantic::LineBreak);
    return object;
}

} // namespace md
