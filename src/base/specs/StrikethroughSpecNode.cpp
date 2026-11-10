//
//  StrikethroughSpecNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "StrikethroughSpecNode.h"
#include "TextDecorationRenderNode.h"

namespace md {

StrikethroughSpecNode::StrikethroughSpecNode(const std::shared_ptr<SpecNode>& at) : at(at) {
}


std::unique_ptr<RenderNode> StrikethroughSpecNode::buildRenderNode(const RenderNodeMetadata& overrides) const {
    if (!at) return std::unique_ptr<RenderNode>();
    auto object = std::make_unique<TextDecorationRenderNode>(at->buildRenderNode(), TextDecoration::StrikeThrough, renderMetadata(overrides));
    return object;
}
}
