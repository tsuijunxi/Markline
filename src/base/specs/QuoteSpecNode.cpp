//
//  QuoteSpecNode.cpp
//  Markline
//
//  Created by tsuijunxi on 24/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "QuoteSpecNode.h"
#include "QuoteRenderNode.h"

namespace md {

QuoteSpecNode::QuoteSpecNode(const std::vector<std::shared_ptr<SpecNode>>& elements) : elements(elements) {
    
}



std::unique_ptr<RenderNode> QuoteSpecNode::buildRenderNode(const RenderNodeMetadata& overrides) const {
    std::unique_ptr<QuoteRenderNode> quote = std::make_unique<QuoteRenderNode>(renderMetadata(overrides));
    for (const auto& element : elements) {
        if (!element) continue;
        std::unique_ptr<RenderNode> child = element->buildRenderNode();
        if (child) quote->appendChild(std::move(child));
    }
    return quote;
}

} // namespace md
