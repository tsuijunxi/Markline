//
//  CodeSyntaxNode.cpp
//  Markline
//
//  Created by tsuijunxi on 20/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "CodeSyntaxNode.h"
#include "InlineCodeSpecNode.h"

namespace md {

std::shared_ptr<SpecNode> CodeSyntaxNode::buildSpecNode() {
    std::shared_ptr<InlineCodeSpecNode> code = std::make_shared<InlineCodeSpecNode>(SyntaxNode::buildSpecNode());
    return bindSpecNode(code);
}

NodeCode CodeSyntaxNode::getNodeCode() {
    return NodeCode::Code;
}

} // namespace md
