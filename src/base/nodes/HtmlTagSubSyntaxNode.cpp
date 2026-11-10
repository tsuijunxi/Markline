//
//  HtmlTagSubSyntaxNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/4/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "HtmlTagSubSyntaxNode.h"
#include "ScriptAnchorSpecNode.h"
#include "ScriptSpecNode.h"
#include "SpecNodeGroup.h"

namespace md {

std::shared_ptr<SpecNode> HtmlTagSubSyntaxNode::buildSpecNode() {
    std::vector<std::shared_ptr<SpecNode>> elements;
    for(auto& node : this->mChildren) {
        elements.push_back(node->buildSpecNode());
    }
    std::shared_ptr<SpecNodeGroup> rowElement = std::make_shared<SpecNodeGroup>(elements);
    std::shared_ptr<ScriptSpecNode> scriptElement = std::make_shared<ScriptSpecNode>(ScriptAnchorSpecNode::get(), rowElement->simplify(),nullptr);
    return bindSpecNode(scriptElement);
}

} // namespace md
