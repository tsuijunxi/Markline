//
//  ListSpecNode.cpp
//  Markline
//
//  Created by tsuijunxi on 27/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ListSpecNode.h"
#include "ListRenderNode.h"

namespace md {

ListSpecNode::ListSpecNode(const std::vector<std::shared_ptr<SpecNode>>& elements) : elements(elements) {
    
}



std::unique_ptr<RenderNode> ListSpecNode::buildRenderNode(const RenderNodeMetadata& overrides) const {
    std::unique_ptr<ListRenderNode> list = std::make_unique<ListRenderNode>(renderMetadata(overrides));
    for (const auto& element : elements) {
        if (!element) continue;
        std::unique_ptr<RenderNode> child = element->buildRenderNode();
        if (child) list->appendChild(std::move(child));
    }
    return list;
}

} // namespace md
