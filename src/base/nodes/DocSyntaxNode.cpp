//
//  DocSyntaxNode.cpp
//  Markline
//
//  Created by tsuijunxi on 18/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "DocSyntaxNode.h"
#include "DocumentSpecNode.h"


namespace md {

std::shared_ptr<SpecNode> DocSyntaxNode::buildSpecNode() {
    std::vector<std::shared_ptr<SpecNode>> children;
    children.reserve(mChildren.size());
    for (const auto& node : mChildren) {
        if (!node) continue;
        const std::shared_ptr<SpecNode> child = node->buildSpecNode();
        if (child) children.push_back(child);
    }
    return bindSpecNode(std::make_shared<DocumentSpecNode>(std::move(children)));
}

} // namespace md
