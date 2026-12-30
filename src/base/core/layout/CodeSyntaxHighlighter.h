//
//  CodeSyntaxHighlighter.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "CodeSyntax.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace md {

class CodeSyntaxHighlighter final {
public:
    static std::vector<CodeTokenInput> tokens(const std::string& language, const std::string& code,
                                              CodeHighlightWindow* window = nullptr);
    static const char* styleToken(CodeTokenKind kind);
    static uint32_t foregroundRGBA(CodeTokenKind kind);

private:
    static std::vector<CodeTokenInput> tokensFromCaptures(const std::string& code, const std::vector<CodeBlockSyntaxCapture>& captures,
                                                         size_t byteOffset, size_t lineOffset);
};

}
