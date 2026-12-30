//
//  CodeSyntaxHighlighter.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "CodeSyntaxHighlighter.h"
#include "LayoutEnvironment.h"
#include "TreeSitterCCodeBlockProvider.h"
#include "TreeSitterJsonCodeBlockProvider.h"
#include "TreeSitterPythonCodeBlockProvider.h"
#include "TreeSitterScriptCodeBlockProvider.h"

#include <algorithm>
#include <cctype>

namespace md {
namespace {

CodeTokenKind kindForCapture(const std::string& name) {
    // The built-in queries emit these frequently. Preserve the generic
    // case-insensitive mapping for composite and third-party capture names.
    if (name == "type") return CodeTokenKind::Type;
    if (name == "number") return CodeTokenKind::Number;
    if (name == "keyword") return CodeTokenKind::Keyword;
    if (name == "operator") return CodeTokenKind::Operator;
    if (name == "delimiter") return CodeTokenKind::Plain;
    std::string normalized = name;
    for (char& value : normalized) value = static_cast<char>(std::tolower(static_cast<unsigned char>(value)));
    if (normalized.find("keyword") != std::string::npos || normalized.find("constant.builtin") != std::string::npos) return CodeTokenKind::Keyword;
    if (normalized.find("string") != std::string::npos || normalized.find("character") != std::string::npos) return CodeTokenKind::String;
    if (normalized.find("comment") != std::string::npos) return CodeTokenKind::Comment;
    if (normalized.find("number") != std::string::npos || normalized.find("float") != std::string::npos) return CodeTokenKind::Number;
    if (normalized.find("operator") != std::string::npos || normalized.find("punctuation") != std::string::npos) return CodeTokenKind::Operator;
    if (normalized.find("type") != std::string::npos || normalized.find("constructor") != std::string::npos) return CodeTokenKind::Type;
    if (normalized.find("function") != std::string::npos || normalized.find("method") != std::string::npos) return CodeTokenKind::Function;
    if (normalized.find("property") != std::string::npos || normalized.find("field") != std::string::npos) return CodeTokenKind::Property;
    if (normalized.find("preproc") != std::string::npos || normalized.find("directive") != std::string::npos) return CodeTokenKind::Preprocessor;
    return CodeTokenKind::Plain;
}

struct LineRange { size_t start = 0; size_t end = 0; };

std::string canonicalLanguage(std::string language) {
    std::transform(language.begin(), language.end(), language.begin(), [](char value) {
        return static_cast<char>(std::tolower(static_cast<unsigned char>(value)));
    });
    if (language == "js" || language == "jsx") return "javascript";
    if (language == "ts" || language == "tsx") return "typescript";
    if (language == "py") return "python";
    if (language == "c++" || language == "cxx" || language == "cc") return "cpp";
    if (language == "jsonc") return "json";
    return language;
}

std::vector<LineRange> lineRanges(const std::string& code, size_t start) {
    std::vector<LineRange> result;
    for (size_t i = start; i < code.size(); ++i) {
        if (code[i] == '\n') {
            result.push_back({start, i});
            start = i + 1;
        }
    }
    result.push_back({start, code.size()});
    return result;
}

}

std::vector<CodeTokenInput> CodeSyntaxHighlighter::tokensFromCaptures(const std::string& code, const std::vector<CodeBlockSyntaxCapture>& captures,
                                                                    size_t byteOffset, size_t lineOffset) {
    std::vector<CodeTokenInput> result;
    const std::vector<LineRange> lines = lineRanges(code, byteOffset);
    result.reserve(captures.size());
    size_t firstLineIndex = 0;
    for (const auto& capture : captures) {
        const size_t start = std::min(capture.startByte, code.size());
        const size_t end = std::min(capture.endByte, code.size());
        if (capture.captureName.empty() || end <= start) continue;
        const CodeTokenKind kind = kindForCapture(capture.captureName);
        // Incrementally advance the line cursor for source-ordered captures.
        // External capture providers may also supply overlapping ranges out of order.
        if (firstLineIndex && lines[firstLineIndex - 1].end > start) firstLineIndex = 0;
        while (firstLineIndex < lines.size() && lines[firstLineIndex].end <= start) ++firstLineIndex;
        for (size_t line = firstLineIndex; line < lines.size(); ++line) {
            const LineRange& lineRange = lines[line];
            if (lineRange.start >= end) break;
            const size_t tokenStart = std::max(start, lineRange.start);
            const size_t tokenEnd = std::min(end, lineRange.end);
            if (tokenEnd <= tokenStart) continue;
            CodeTokenInput token;
            token.kind = kind;
            token.line = lineOffset + line;
            token.startColumn = tokenStart - lineRange.start;
            token.endColumn = tokenEnd - lineRange.start;
            token.sourceRange.start = static_cast<int>(tokenStart);
            token.sourceRange.end = static_cast<int>(tokenEnd);
            result.push_back(token);
        }
    }
    const auto earlier = [](const CodeTokenInput& left, const CodeTokenInput& right) {
        if (left.sourceRange.start != right.sourceRange.start) return left.sourceRange.start < right.sourceRange.start;
        if (left.sourceRange.end != right.sourceRange.end) return left.sourceRange.end < right.sourceRange.end;
        return static_cast<int>(left.kind) < static_cast<int>(right.kind);
    };
    if (!std::is_sorted(result.begin(), result.end(), earlier)) std::sort(result.begin(), result.end(), earlier);
    return result;
}

std::vector<CodeTokenInput> CodeSyntaxHighlighter::tokens(const std::string& language, const std::string& code,
                                                         CodeHighlightWindow* window) {
    if (window) window->prefixReused = false;
#if defined(MARKLINE_HAS_TREE_SITTER) && MARKLINE_HAS_TREE_SITTER
    const std::string canonical = canonicalLanguage(language);
    std::vector<CodeBlockSyntaxCapture> captures;
    if (canonical == "c" || canonical == "cpp") {
        captures = TreeSitterCCodeBlockProvider::captures(canonical, code, window);
    } else if (canonical == "javascript" || canonical == "typescript") {
        captures = TreeSitterScriptCodeBlockProvider::captures(canonical, code);
    } else if (canonical == "python") {
        captures = TreeSitterPythonCodeBlockProvider::captures(code);
    } else if (canonical == "json") {
        captures = TreeSitterJsonCodeBlockProvider::captures(code);
    }
    if (window && window->prefixReused)
        return tokensFromCaptures(code, captures, window->byteOffset, window->lineOffset);
    return tokensFromCaptures(code, captures, 0, 0);
#else
    (void)language;
    (void)code;
    return {};
#endif
}

const char* CodeSyntaxHighlighter::styleToken(CodeTokenKind kind) {
    switch (kind) {
        case CodeTokenKind::Keyword: return "code.keyword";
        case CodeTokenKind::String: return "code.string";
        case CodeTokenKind::Comment: return "code.comment";
        case CodeTokenKind::Number: return "code.number";
        case CodeTokenKind::Operator: return "code.operator";
        case CodeTokenKind::Type: return "code.type";
        case CodeTokenKind::Function: return "code.function";
        case CodeTokenKind::Property: return "code.property";
        case CodeTokenKind::Preprocessor: return "code.preprocessor";
        case CodeTokenKind::Plain: return "code.plain";
    }
    return "code.plain";
}

uint32_t CodeSyntaxHighlighter::foregroundRGBA(CodeTokenKind kind) {
    static const auto colors = MarkdownLayoutStyle().codeTokenColors;
    const auto index = static_cast<size_t>(kind);
    return colors[index < colors.size() ? index : 0];
}

}
