//
//  ThSyntaxNode.cpp
//  Markline
//
//  Created by tsuijunxi on 20/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ThSyntaxNode.h"
#include "BoldSpecNode.h"
#include "SpecNodeGroup.h"
#include "Constants.h"
#include <string>

namespace md {

ThSyntaxNode::ThSyntaxNode(const std::string &name, const std::map<std::string, std::string> &attributes) : SyntaxNode(name, attributes) {
    const std::string& alignStr = attributes.find("align") != attributes.end() ? attributes.at("align") : "1";
    if (alignStr == "2") align = Align::Center;
    else if (alignStr == "3") align = Align::Right;
    else align = Align::Left;
}

std::shared_ptr<SpecNode> ThSyntaxNode::buildSpecNode() {
    std::vector<std::shared_ptr<SpecNode>> elements;
    for(auto& node : this->mChildren) {
        std::shared_ptr<BoldSpecNode> boldElement = std::make_shared<BoldSpecNode>(node->buildSpecNode());
        elements.push_back(boldElement);
    }
    std::shared_ptr<SpecNodeGroup> rowElement = std::make_shared<SpecNodeGroup>(elements);
    return bindSpecNode(rowElement->simplify());
}

} // namespace md
