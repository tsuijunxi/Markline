//
//  ParserDiagnostic.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ParserDiagnostic.h"

namespace md {

ParserDiagnostic ParserDiagnostic::create(ParserDiagnosticSeverity severity, ParserDiagnosticKind kind, const std::string& message, const std::string& nodeName,
    SourceRange sourceRange) {
    ParserDiagnostic diagnostic;
    diagnostic.severity = severity;
    diagnostic.kind = kind;
    diagnostic.message = message;
    diagnostic.nodeName = nodeName;
    diagnostic.sourceRange = sourceRange;
    return diagnostic;
}

}
