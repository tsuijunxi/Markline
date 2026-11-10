//
//  SyntaxNodeCode.h
//  Markline
//
//  Created by tsuijunxi on 17/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <memory>

namespace md { class SyntaxNode; }

namespace md {

enum class NodeCode {
    Base = 0,
    Text = 1,
    Bold = 2,
    Italic = 3,
    Code = 4,
    Link = 5,
    Strikethrough = 6,
    Underline = 7,
    UnorderedList = 8,
    OrderedList = 9,
    Extension = 90,
};

class SyntaxNodeClassifier final {
public:
    static bool isUnorderedList(const std::shared_ptr<SyntaxNode>& node);
    static bool isOrderedList(const std::shared_ptr<SyntaxNode>& node);
};
}
