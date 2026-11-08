#pragma once

#include "CodeSyntax.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace md {

class CodeSyntaxHighlighter final {
public:
    static std::vector<CodeTokenInput> tokens(const std::string& language, const std::string& code);
    static const char* styleToken(CodeTokenKind kind);
    static uint32_t foregroundRGBA(CodeTokenKind kind);

private:
    static std::vector<CodeTokenInput> tokensFromCaptures(const std::string& code, const std::vector<CodeBlockSyntaxCapture>& captures);
};

}
