//
//  HrefSyntaxNode.cpp
//  Markline
//
//  Created by tsuijunxi on 20/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "HrefSyntaxNode.h"
#include "SpecNodeGroup.h"

namespace md {

std::shared_ptr<SpecNode> HrefSyntaxNode::buildSpecNode() {
    std::vector<std::shared_ptr<SpecNode>> elements;
    for (auto& node : mChildren) {
        std::shared_ptr<SpecNode> element = node->buildSpecNode();
        elements.push_back(element);
    }
    std::shared_ptr<SpecNodeGroup> link = std::make_shared<SpecNodeGroup>(elements);
    const auto href = mAttributes.find("href");
    if (href != mAttributes.end() && !href->second.empty()) {
        link->interaction = InteractionSpec(HitRegionRoleLink, href->second, getSourceRange(), stableNodeId());
    }
    return bindSpecNode(link);
}

NodeCode HrefSyntaxNode::getNodeCode() {
    return NodeCode::Link;
}

} // namespace md
