//
//  MarkdownSyntaxCandidates.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "ParserDiagnostic.h"

#include <string>
#include <vector>

namespace md {

struct MarkdownSyntaxAstCandidate {
    MarkdownSyntaxAstKind kind = MarkdownSyntaxAstKind::FootnoteReference;
    SourceRange sourceRange;
    std::string stableId;
    std::string sourceText;
    std::string label;
    std::string semanticText;
    bool preserveSourceText = true;
};

class MarkdownSyntaxCandidateCollector final {
public:
    static std::vector<MarkdownSyntaxAstCandidate> collect(const std::vector<ParserDiagnostic>& diagnostics);
    static std::vector<MarkdownSyntaxAstCandidate> collect(const std::vector<ParserDiagnostic>& diagnostics, const std::string& source);
    static const char* kindName(MarkdownSyntaxAstKind kind);
};

}
