//
//  TreeSitterJsonCodeBlockProvider.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "TreeSitterJsonCodeBlockProvider.h"
#include "SyntaxTree.h"

#include <string>
#include <vector>

namespace md {
namespace {
const char kJsonHighlightQuery[] =
    "(pair key: (_) @string.special.key)\n"
    "(string) @string\n"
    "(number) @number\n"
    "[(null) (true) (false)] @constant.builtin\n"
    "(escape_sequence) @escape\n"
    "(comment) @comment\n";
}

std::vector<CodeBlockSyntaxCapture> TreeSitterJsonCodeBlockProvider::captures(const std::string& code) {
    return thirdparty::parseSyntax(thirdparty::SyntaxLanguage::Json, code, kJsonHighlightQuery);
}

}
