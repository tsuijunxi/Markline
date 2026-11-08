#pragma once

#include "CodeSyntaxHighlighter.h"

#include <string>
#include <vector>

namespace md {

class TreeSitterPythonCodeBlockProvider final {
public:
    static std::vector<CodeBlockSyntaxCapture> captures(const std::string& code);
};

}
