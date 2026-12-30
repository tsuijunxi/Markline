//
//  TreeSitterCCodeBlockProvider.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "CodeSyntaxHighlighter.h"

#include <string>
#include <vector>

namespace md {

class TreeSitterCCodeBlockProvider final {
public:
    static std::vector<CodeBlockSyntaxCapture> captures(const std::string& language, const std::string& code,
                                                         CodeHighlightWindow* window = nullptr);
};

}
