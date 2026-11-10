//
//  MarkdownSyntaxCandidates.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "MarkdownSyntaxCandidates.h"

#include <utility>

namespace md {

const char* MarkdownSyntaxCandidateCollector::kindName(MarkdownSyntaxAstKind kind) {
    switch (kind) {
        case MarkdownSyntaxAstKind::None: return "none";
        case MarkdownSyntaxAstKind::FootnoteReference: return "footnote-reference";
        case MarkdownSyntaxAstKind::FootnoteDefinition: return "footnote-definition";
        case MarkdownSyntaxAstKind::DefinitionList: return "definition-list";
    }
    return "none";
}

std::vector<MarkdownSyntaxAstCandidate> MarkdownSyntaxCandidateCollector::collect(const std::vector<ParserDiagnostic>& diagnostics) {
    std::vector<MarkdownSyntaxAstCandidate> result;
    for (const auto& diagnostic : diagnostics) {
        const MarkdownSyntaxAstKind kind = diagnostic.syntaxKind;
        if (kind == MarkdownSyntaxAstKind::None) continue;
        if (!diagnostic.sourceRange.isValid()) continue;
        MarkdownSyntaxAstCandidate candidate;
        candidate.kind = kind;
        candidate.sourceRange = diagnostic.sourceRange;
        candidate.stableId = std::string("unsupported/") + kindName(kind) + "/" + std::to_string(diagnostic.sourceRange.start) + ":" +
                             std::to_string(diagnostic.sourceRange.end);
        result.push_back(std::move(candidate));
    }
    return result;
}

std::vector<MarkdownSyntaxAstCandidate> MarkdownSyntaxCandidateCollector::collect(const std::vector<ParserDiagnostic>& diagnostics, const std::string& source) {
    auto result = collect(diagnostics);
    for (auto& candidate : result) {
        const size_t start = static_cast<size_t>(candidate.sourceRange.start);
        const size_t end = static_cast<size_t>(candidate.sourceRange.end);
        if (start <= end && end <= source.size()) {
            candidate.sourceText = source.substr(start, end - start);
            if (candidate.kind == MarkdownSyntaxAstKind::FootnoteReference || candidate.kind == MarkdownSyntaxAstKind::FootnoteDefinition) {
                const size_t labelStart = candidate.sourceText.find("[^") + 2;
                const size_t labelEnd = candidate.sourceText.find(']', labelStart);
                if (labelStart >= 2 && labelEnd != std::string::npos) {
                    candidate.label = candidate.sourceText.substr(labelStart, labelEnd - labelStart);
                    const size_t body = candidate.sourceText.find(": ", labelEnd);
                    candidate.semanticText = body == std::string::npos ? candidate.label : candidate.sourceText.substr(body + 2);
                }
            } else {
                candidate.semanticText = candidate.sourceText;
            }
        }
    }
    return result;
}

}
