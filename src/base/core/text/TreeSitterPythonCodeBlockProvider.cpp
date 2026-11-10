//
//  TreeSitterPythonCodeBlockProvider.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "TreeSitterPythonCodeBlockProvider.h"
#include "SyntaxTree.h"

#include <string>
#include <vector>

namespace md {
namespace {
const char kPythonHighlightQuery[] =
    "(call function: (identifier) @function)\n"
    "(function_definition name: (identifier) @function)\n"
    "(attribute attribute: (identifier) @property)\n"
    "(type (identifier) @type)\n"
    "[(none) (true) (false)] @constant.builtin\n"
    "[(integer) (float)] @number\n"
    "(comment) @comment\n"
    "(string) @string\n"
    "[\"as\" \"assert\" \"async\" \"await\" \"break\" \"class\" "
    "\"continue\" \"def\" \"del\" \"elif\" \"else\" \"except\" "
    "\"finally\" \"for\" \"from\" \"global\" \"if\" \"import\" "
    "\"lambda\" \"pass\" \"raise\" \"return\" \"try\" \"while\" "
    "\"with\" \"yield\" \"match\" \"case\"] @keyword\n";
}

std::vector<CodeBlockSyntaxCapture> TreeSitterPythonCodeBlockProvider::captures(const std::string& code) {
    return thirdparty::parseSyntax(thirdparty::SyntaxLanguage::Python, code, kPythonHighlightQuery);
}

}
