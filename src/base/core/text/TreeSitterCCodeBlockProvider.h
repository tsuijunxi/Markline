#pragma once

#include "CodeSyntaxHighlighter.h"

#include <string>
#include <vector>

namespace md {

class TreeSitterCCodeBlockProvider final {
public:
    static std::vector<CodeBlockSyntaxCapture> captures(const std::string& language, const std::string& code);
};

}
