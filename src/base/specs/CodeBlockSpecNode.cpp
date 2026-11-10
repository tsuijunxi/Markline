//
//  CodeBlockSpecNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "CodeBlockSpecNode.h"
#include "DiagnosticTimer.h"

#include "CodeSyntaxHighlighter.h"
#include "CodeBlockRenderNode.h"
#include "LeafRenderNode.h"

#include <algorithm>
#include <cstdio>

namespace md {
namespace {

class CodeBlockPerformanceTrace final {
public:
    static void write(const std::string& language, size_t sourceBytes, size_t lineCount, size_t tokenCount, uint64_t highlightNanoseconds, uint64_t totalNanoseconds) {
#if MARKLINE_DEBUG_DIAGNOSTICS && defined(MARKLINE_ENABLE_DIAGNOSTIC_LOGS) && MARKLINE_ENABLE_DIAGNOSTIC_LOGS
        std::fprintf(stderr, "[MarklineCode] language=%s bytes=%zu lines=%zu tokens=%zu highlight=%.2fms build=%.2fms\n", language.empty() ? "plain" : language.c_str(), sourceBytes, lineCount, tokenCount, milliseconds(highlightNanoseconds), milliseconds(totalNanoseconds));
        std::fflush(stderr);
#else
        (void)language;
        (void)sourceBytes;
        (void)lineCount;
        (void)tokenCount;
        (void)highlightNanoseconds;
        (void)totalNanoseconds;
#endif
    }

private:
    static double milliseconds(uint64_t nanoseconds) { return static_cast<double>(nanoseconds) / 1000000.0; }
};

} // namespace

CodeBlockSpecNode::CodeBlockSpecNode(std::string source, std::string language, int sourceOffset, std::vector<SourceRange> textSourceRanges)
    : source_(std::move(source)), language_(std::move(language)), sourceOffset_(sourceOffset), textSourceRanges_(std::move(textSourceRanges)) {}


std::unique_ptr<RenderNode> CodeBlockSpecNode::buildRenderNode(const RenderNodeMetadata& overrides) const {
    const DiagnosticTimer buildTimer;
    std::unique_ptr<CodeBlockRenderNode> code = std::make_unique<CodeBlockRenderNode>(renderMetadata(overrides));
    code->setLanguage(language_);
    code->setCodeText(source_);
    code->setStyleToken("code.block");

    const DiagnosticTimer highlightTimer;
    const std::vector<CodeTokenInput> tokens = CodeSyntaxHighlighter::tokens(language_, source_);
#if MARKLINE_DEBUG_DIAGNOSTICS
    const uint64_t highlightNanoseconds = highlightTimer.elapsedNanoseconds();
#endif
    size_t lineStart = 0;
    size_t lineIndex = 0;
#if MARKLINE_DEBUG_DIAGNOSTICS
    size_t lineCount = 0;
#endif
    size_t tokenIndex = 0;
    do {
        const size_t newline = source_.find('\n', lineStart);
        size_t lineEnd = newline == std::string::npos ? source_.size() : newline;
        if (lineEnd > lineStart && source_[lineEnd - 1] == '\r') --lineEnd;

        auto line = std::make_unique<CodeLineRenderNode>();
        line->setSourceRange(sourceOffset_ >= 0 ? SourceRange{sourceOffset_ + static_cast<int>(lineStart), sourceOffset_ + static_cast<int>(lineEnd)}
            : sourceRange);
        line->setText(source_.substr(lineStart, lineEnd - lineStart));
        if (textSourceRanges_.size() == source_.size() && lineStart < lineEnd) {
            std::vector<SourceRange> ranges(textSourceRanges_.begin() + lineStart, textSourceRanges_.begin() + lineEnd);
            line->setSourceRange({ranges.front().start, ranges.back().end});
            line->setTextSourceRanges(std::move(ranges));
        }
        std::vector<FrameRenderTextRun> runs;
        while (tokenIndex < tokens.size() && tokens[tokenIndex].line < lineIndex) ++tokenIndex;
        while (tokenIndex < tokens.size() && tokens[tokenIndex].line == lineIndex) {
            const CodeTokenInput& token = tokens[tokenIndex++];
            const size_t start = std::min(token.startColumn, lineEnd - lineStart);
            const size_t end = std::min(token.endColumn, lineEnd - lineStart);
            if (end <= start) continue;
            FrameRenderTextRun run;
            run.startByte = start;
            run.endByte = end;
            run.styleToken = CodeSyntaxHighlighter::styleToken(token.kind);
            run.codeTokenKind = token.kind;
            run.foregroundRGBA = CodeSyntaxHighlighter::foregroundRGBA(token.kind);
            run.hasForegroundColor = true;
            runs.push_back(std::move(run));
        }
        line->setTextRuns(std::move(runs));
        code->appendChild(std::move(line));
        MARKLINE_DIAGNOSTIC(++lineCount);

        if (newline == std::string::npos) break;
        lineStart = newline + 1;
        ++lineIndex;
    } while (lineStart < source_.size());
    MARKLINE_DIAGNOSTIC(CodeBlockPerformanceTrace::write(language_, source_.size(), lineCount, tokens.size(), highlightNanoseconds, buildTimer.elapsedNanoseconds()));
    return code;
}

} // namespace md
