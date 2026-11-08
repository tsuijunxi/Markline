//
//  SyntaxNodeCode.cpp
//  Markline
//
//  Created by tsuijunxi on 2023/7/15.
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
