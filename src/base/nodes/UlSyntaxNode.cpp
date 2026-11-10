//
//  UlSyntaxNode.cpp
//  Markline
//
//  Created by tsuijunxi on 17/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "UlSyntaxNode.h"
#include "ListSpecNode.h"
#include "ListItemSpecNode.h"
#include "LiSyntaxNode.h"

namespace md {
std::shared_ptr<SpecNode> UlSyntaxNode::buildSpecNode() {
    std::vector<std::shared_ptr<SpecNode>> elements;
    for(auto& node : mChildren) {
        std::shared_ptr<LiSyntaxNode> liNode = std::dynamic_pointer_cast<LiSyntaxNode>(node);
        if (!liNode) continue;
        std::shared_ptr<SpecNode> element = liNode->buildSpecNode(-1, ".");
        elements.push_back(element);
    }
    std::shared_ptr<ListSpecNode> listElement = std::make_shared<ListSpecNode>(elements);
    return bindSpecNode(listElement);
}


SyntaxNodeType UlSyntaxNode::getNodeType() {
    return SyntaxNodeType::SyntaxNodeTypeBlock;
}

std::string UlSyntaxNode::getRawContent() {
    std::string result;
    for (int i = 0; i < mChildren.size(); ++i) {
        auto& node = mChildren[i];
        if (!node) continue;
        result += "\n- ";

        for (auto &n: node->mChildren) {
            if (n) result += n->getName();
        }

        if (i == mChildren.size() - 1) {
            result += "\n";
        }
    }
    return result;
}

NodeCode UlSyntaxNode::getNodeCode() {
    return NodeCode::UnorderedList;
}


}
