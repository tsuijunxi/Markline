//
//  SyntaxNodeCode.cpp
//  Markline
//
//  Created by tsuijunxi on 2026/7/15.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "SyntaxNodeCode.h"
#include "SyntaxNode.h"

namespace md {

bool SyntaxNodeClassifier::isUnorderedList(const std::shared_ptr<SyntaxNode>& node) {
    return node && node->getNodeCode() == NodeCode::UnorderedList;
}

bool SyntaxNodeClassifier::isOrderedList(const std::shared_ptr<SyntaxNode>& node) {
    return node && node->getNodeCode() == NodeCode::OrderedList;
}

}
