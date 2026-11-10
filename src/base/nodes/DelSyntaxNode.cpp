//
//  DelSyntaxNode.cpp
//  Markline
//
//  Created by tsuijunxi on 20/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "DelSyntaxNode.h"
#include "StrikethroughSpecNode.h"
#include "SpecNodeGroup.h"

namespace md {

std::shared_ptr<SpecNode> DelSyntaxNode::buildSpecNode() {
    std::vector<std::shared_ptr<SpecNode>> elements;
    for(auto& node : this->mChildren) {
        std::shared_ptr<StrikethroughSpecNode> uulineElement = std::make_shared<StrikethroughSpecNode>(node->buildSpecNode());
        elements.push_back(uulineElement);
    }
    std::shared_ptr<SpecNodeGroup> rowElement = std::make_shared<SpecNodeGroup>(elements);
    return bindSpecNode(rowElement->simplify());
}


NodeCode DelSyntaxNode::getNodeCode() {
    return NodeCode::Strikethrough;
}

} // namespace md
