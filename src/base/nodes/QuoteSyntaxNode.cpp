//
//  QuoteSyntaxNode.cpp
//  Markline
//
//  Created by tsuijunxi on 20/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "QuoteSyntaxNode.h"
#include "EmptySpecNode.h"
#include "SpecNodeGroup.h"
#include "QuoteSpecNode.h"

namespace md {

SyntaxNodeType QuoteSyntaxNode::getNodeType() {
    return SyntaxNodeType::SyntaxNodeTypeBlock;
}

std::shared_ptr<SpecNode> QuoteSyntaxNode::buildSpecNode() {
    std::vector<std::shared_ptr<SpecNode>> elements;
    for(auto& node : mChildren) {
        elements.push_back(node->buildSpecNode());
    }
    std::shared_ptr<QuoteSpecNode> quoteElement = std::make_shared<QuoteSpecNode>(elements);
    return bindSpecNode(quoteElement);
}

} // namespace md
