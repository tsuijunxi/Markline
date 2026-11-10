//
//  ParagraphSyntaxNode.cpp
//  Markline
//
//  Created by tsuijunxi on 19/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ParagraphSyntaxNode.h"
#include "InlineContent.h"
#include "SpecNodeGroup.h"
#include "ParagraphSpecNode.h"

namespace md {

SyntaxNodeType ParagraphSyntaxNode::getNodeType() {
    return SyntaxNodeType::SyntaxNodeTypeBlock;
}

std::shared_ptr<SpecNode> ParagraphSyntaxNode::buildSpecNode() {
    std::shared_ptr<SpecNode> element = SyntaxNode::buildSpecNode();
    std::shared_ptr<SyntaxNode> parent = getParent().lock();
    const bool haveParagraphSpace = parent && !parent->mChildren.empty() &&
        getBorthOrder() >= 0 &&
        static_cast<size_t>(getBorthOrder()) + 1 < parent->mChildren.size();
    std::shared_ptr<ParagraphSpecNode> paragraph = std::make_shared<ParagraphSpecNode>(element, haveParagraphSpace, buildInlineItems(*this));
    return bindSpecNode(paragraph);
}

} // namespace md
