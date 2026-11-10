//
//  OlSyntaxNode.cpp
//  Markline
//
//  Created by tsuijunxi on 17/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "OlSyntaxNode.h"
#include "EmptySpecNode.h"
#include "SpecNodeGroup.h"
#include "ListSpecNode.h"
#include "LiSyntaxNode.h"
#include "ListItemSpecNode.h"

#include <algorithm>

namespace md {

namespace {

int listStart(const std::map<std::string, std::string>& attributes) {
    auto start = attributes.find("start");
    if (start == attributes.end()) start = attributes.find("index");
    if (start == attributes.end()) return 1;
    try {
        size_t consumed = 0;
        const int value = std::stoi(start->second, &consumed);
        return consumed == start->second.size() ? std::max(0, value) : 1;
    } catch (...) {
        return 1;
    }
}

}

OlSyntaxNode::OlSyntaxNode(const std::string& name, const std::map<std::string, std::string>& attributes) : SyntaxNode(name, attributes) {
    firstOrderIndex_ = listStart(attributes);
    const auto delimiter = attributes.find("delimiter");
    if (delimiter != attributes.end() && !delimiter->second.empty()) {
        orderDelimiter_ = delimiter->second;
    }
}

std::shared_ptr<SpecNode> OlSyntaxNode::buildSpecNode() {
    std::vector<std::shared_ptr<SpecNode>> elements;
    for (size_t i = 0; i < mChildren.size(); ++i) {
        std::shared_ptr<LiSyntaxNode> liNode = std::dynamic_pointer_cast<LiSyntaxNode>(mChildren[i]);
        if (!liNode) continue;
        std::shared_ptr<SpecNode> la = liNode->buildSpecNode(firstOrderIndex_ + static_cast<int>(i), orderDelimiter_);
        elements.push_back(la);
    }
    std::shared_ptr<ListSpecNode> listElement = std::make_shared<ListSpecNode>(elements);
    return bindSpecNode(listElement);
}


SyntaxNodeType OlSyntaxNode::getNodeType() {
    return SyntaxNodeType::SyntaxNodeTypeBlock;
}

NodeCode OlSyntaxNode::getNodeCode() {
    return NodeCode::OrderedList;
}

} // namespace md
