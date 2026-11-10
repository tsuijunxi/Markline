//
//  ParserDiagnostic.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "InteractionTypes.h"

#include <string>

namespace md {

enum class ParserDiagnosticSeverity {
    Info,
    Warning,
    Error
};

enum class ParserDiagnosticKind {
    ParseError,
    BudgetExceeded,
    InvalidUtf8,
    UnsupportedBlock,
    UnsupportedSpan,
    RawHtml,
    HtmlInline,
    UnsafeUrl,
    DisallowedHtmlTag,
    StrippedHtmlAttribute
};

enum class MarkdownSyntaxAstKind {
    None = -1,
    FootnoteReference,
    FootnoteDefinition,
    DefinitionList
};

struct ParserDiagnostic {
    ParserDiagnosticSeverity severity = ParserDiagnosticSeverity::Info;
    ParserDiagnosticKind kind = ParserDiagnosticKind::ParseError;
    std::string message;
    std::string nodeName;
    SourceRange sourceRange;
    // Typed unsupported syntax, independent of the human-readable node name.
    MarkdownSyntaxAstKind syntaxKind = MarkdownSyntaxAstKind::None;

    static ParserDiagnostic create(ParserDiagnosticSeverity severity, ParserDiagnosticKind kind, const std::string& message,
        const std::string& nodeName = std::string(), SourceRange sourceRange = SourceRange());
};

}
