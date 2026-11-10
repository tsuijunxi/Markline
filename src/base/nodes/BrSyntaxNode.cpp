//
//  BrSyntaxNode.cpp
//  Markline
//
//  Created by tsuijunxi on 20/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "BrSyntaxNode.h"
#include "LineBreakSpecNode.h"

namespace md {

std::shared_ptr<SpecNode> BrSyntaxNode::buildSpecNode() {
    std::shared_ptr<LineBreakSpecNode> lineBreak = LineBreakSpecNode::get();
    return bindSpecNode(lineBreak);
}

SyntaxNodeType BrSyntaxNode::getNodeType() {
    return SyntaxNodeType::SyntaxNodeTypeBlock;
}

std::string BrSyntaxNode::getRawContent() {
    return "\n";
}

} // namespace md
