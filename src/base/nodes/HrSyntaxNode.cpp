//
//  HrSyntaxNode.cpp
//  Markline
//
//  Created by tsuijunxi on 20/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "HrSyntaxNode.h"
#include "HorizontalRuleSpecNode.h"
#include "SyntaxNode.h"

namespace md {

std::shared_ptr<SpecNode> HrSyntaxNode::buildSpecNode() {
    std::shared_ptr<HorizontalRuleSpecNode> rule = std::make_shared<HorizontalRuleSpecNode>();
    return bindSpecNode(rule);
}



SyntaxNodeType HrSyntaxNode::getNodeType() {
    return SyntaxNodeType::SyntaxNodeTypeBlock;
}

} // namespace md
