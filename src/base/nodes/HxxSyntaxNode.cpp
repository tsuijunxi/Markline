//
//  HxxSyntaxNode.cpp
//  Markline
//
//  Created by tsuijunxi on 17/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "HxxSyntaxNode.h"
#include "InlineContent.h"
#include "SpecNodeGroup.h"
#include "HeadingSpecNode.h"
#include "ParagraphSpecNode.h"

#include <algorithm>

namespace md {

std::shared_ptr<SpecNode> HxxSyntaxNode::buildSpecNode() {
    int level = 1;
    const auto entry = mAttributes.find("level");
    if (entry != mAttributes.end()) {
        try {
            size_t consumed = 0;
            const int parsed = std::stoi(entry->second, &consumed);
            if (consumed == entry->second.size()) level = parsed;
        } catch (...) {
        }
    }
    level = std::max(1, std::min(6, level));
    std::vector<std::shared_ptr<SpecNode>> elements;
    for(auto& node : mChildren) {
        elements.push_back(node->buildSpecNode());
    }
    std::shared_ptr<SpecNodeGroup> rowElement = std::make_shared<SpecNodeGroup>(elements);
    std::shared_ptr<ParagraphSpecNode> paragraph = std::make_shared<ParagraphSpecNode>(rowElement->simplify(), false, buildInlineItems(*this));
    bindSpecNode(paragraph);
    std::shared_ptr<HeadingSpecNode> heading = std::make_shared<HeadingSpecNode>(paragraph, level);
    return bindSpecNode(heading);
}

SyntaxNodeType HxxSyntaxNode::getNodeType() {
    return SyntaxNodeType::SyntaxNodeTypeBlock;
}

} // namespace md
