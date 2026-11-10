//
//  BoldSyntaxNode.cpp
//  Markline
//
//  Created by tsuijunxi on 20/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "BoldSyntaxNode.h"
#include "BoldSpecNode.h"
#include "SpecNodeGroup.h"

namespace md {

std::shared_ptr<SpecNode> BoldSyntaxNode::buildSpecNode() {
    std::vector<std::shared_ptr<SpecNode>> elements;
    for(auto& node : this->mChildren) {
        std::shared_ptr<BoldSpecNode> boldElement = std::make_shared<BoldSpecNode>(node->buildSpecNode());
        elements.push_back(boldElement);
    }
    std::shared_ptr<SpecNodeGroup> rowElement = std::make_shared<SpecNodeGroup>(elements);
    return bindSpecNode(rowElement->simplify());
}

NodeCode BoldSyntaxNode::getNodeCode() {
    return NodeCode::Bold;
}

} // namespace md
