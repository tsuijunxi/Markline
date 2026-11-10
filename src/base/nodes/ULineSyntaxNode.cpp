//
//  ULineSyntaxNode.cpp
//  Markline
//
//  Created by tsuijunxi on 20/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ULineSyntaxNode.h"
#include "UnderlineSpecNode.h"
#include "SpecNodeGroup.h"

namespace md {

std::shared_ptr<SpecNode> ULineSyntaxNode::buildSpecNode() {
    std::vector<std::shared_ptr<SpecNode>> elements;
    for(auto& node : this->mChildren) {
        elements.push_back(std::make_shared<UnderlineSpecNode>(node->buildSpecNode()));
    }
    std::shared_ptr<SpecNodeGroup> rowElement = std::make_shared<SpecNodeGroup>(elements);
    return bindSpecNode(rowElement->simplify());
}

NodeCode ULineSyntaxNode::getNodeCode() {
    return NodeCode::Underline;
}

} // namespace md
