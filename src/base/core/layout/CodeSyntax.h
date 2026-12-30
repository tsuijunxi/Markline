//
//  CodeSyntax.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "InteractionTypes.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace md {

// UTF-8 byte offsets into the original code, independent of the syntax provider.
struct CodeBlockSyntaxCapture {
    std::string captureName;
    size_t startByte = 0;
    size_t endByte = 0;
};

// A caller may offer complete, immutable lines from a specific publication.
// Only the parser which produced that text may confirm the prefix. On success
// captures and tokens cover the suffix, with absolute source and line offsets.
struct CodeHighlightWindow {
    std::shared_ptr<const std::string> currentText;
    std::shared_ptr<const std::string> previousText;
    size_t byteOffset = 0;
    size_t lineOffset = 0;
    bool prefixReused = false;
};

enum class CodeTokenKind : uint8_t {
    Plain,
    Keyword,
    String,
    Comment,
    Number,
    Operator,
    Type,
    Function,
    Property,
    Preprocessor
};

struct CodeTokenInput {
    CodeTokenKind kind = CodeTokenKind::Plain;
    size_t line = 0;
    size_t startColumn = 0;
    size_t endColumn = 0;
    SourceRange sourceRange;
};

}
