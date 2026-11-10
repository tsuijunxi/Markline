//
//  ItalicSyntaxNode.cpp
//  Markline
//
//  Created by tsuijunxi on 20/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ItalicSyntaxNode.h"
#include "ItalicSpecNode.h"
#include "SpecNodeGroup.h"

namespace md {

std::shared_ptr<SpecNode> ItalicSyntaxNode::buildSpecNode() {
    std::vector<std::shared_ptr<SpecNode>> elements;
    for(auto& node : this->mChildren) {
        std::shared_ptr<ItalicSpecNode> itElement = std::make_shared<ItalicSpecNode>(node->buildSpecNode());
        elements.push_back(itElement);
    }
    std::shared_ptr<SpecNodeGroup> rowElement = std::make_shared<SpecNodeGroup>(elements);
    return bindSpecNode(rowElement->simplify());
}

NodeCode ItalicSyntaxNode::getNodeCode() {
    return NodeCode::Italic;
}

} // namespace md
