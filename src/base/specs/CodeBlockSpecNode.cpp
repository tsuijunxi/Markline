//
//  CodeBlockSpecNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "CodeBlockSpecNode.h"
#include "DiagnosticTrace.h"

#include "CodeSyntaxHighlighter.h"
#include "CodeBlockRenderNode.h"
#include "LeafRenderNode.h"

#include <algorithm>

namespace md {
CodeBlockSpecNode::CodeBlockSpecNode(std::string source, std::string language, int sourceOffset, std::vector<SourceRange> textSourceRanges)
    : source_(std::move(source)), language_(std::move(language)), sourceOffset_(sourceOffset), textSourceRanges_(std::move(textSourceRanges)) {}


std::unique_ptr<RenderNode> CodeBlockSpecNode::buildRenderNode(const RenderNodeMetadata& overrides) const {
    diagnostics::CodeBlockTrace trace;
    std::unique_ptr<CodeBlockRenderNode> code = std::make_unique<CodeBlockRenderNode>(renderMetadata(overrides));
    code->setLanguage(language_);
    code->setCodeText(source_);
#if defined(DEBUG) && DEBUG
    code->setStyleToken("code.block");
#endif

    const std::vector<CodeTokenInput> tokens = CodeSyntaxHighlighter::tokens(language_, source_);
    trace.highlighted();
    size_t lineStart = 0;
    size_t lineIndex = 0;
    size_t tokenIndex = 0;
    do {
        const size_t newline = source_.find('\n', lineStart);
        size_t lineEnd = newline == std::string::npos ? source_.size() : newline;
        if (lineEnd > lineStart && source_[lineEnd - 1] == '\r') --lineEnd;

        auto line = std::make_unique<CodeLineRenderNode>();
        line->setSourceRange(sourceOffset_ >= 0 ? SourceRange{sourceOffset_ + static_cast<int>(lineStart), sourceOffset_ + static_cast<int>(lineEnd)}
            : sourceRange);
        // A fence's end changes on every append. Identify a line by its
        // source start instead of inheriting the mutable parent extent.
        if (line->sourceRange().isValid())
            line->setStableNodeId("code-line/" + std::to_string(line->sourceRange().start));
        line->setText(source_.substr(lineStart, lineEnd - lineStart));
        if (textSourceRanges_.size() == source_.size() && lineStart < lineEnd) {
            std::vector<SourceRange> ranges(textSourceRanges_.begin() + lineStart, textSourceRanges_.begin() + lineEnd);
            line->setSourceRange({ranges.front().start, ranges.back().end});
            line->setTextSourceRanges(std::move(ranges));
        }
        std::vector<FrameRenderTextRun> runs;
        while (tokenIndex < tokens.size() && tokens[tokenIndex].line < lineIndex) ++tokenIndex;
        size_t tokenEnd = tokenIndex;
        while (tokenEnd < tokens.size() && tokens[tokenEnd].line == lineIndex) ++tokenEnd;
        runs.reserve(tokenEnd - tokenIndex);
        while (tokenIndex < tokenEnd) {
            const CodeTokenInput& token = tokens[tokenIndex++];
            const size_t start = std::min(token.startColumn, lineEnd - lineStart);
            const size_t end = std::min(token.endColumn, lineEnd - lineStart);
            if (end <= start) continue;
            FrameRenderTextRun run;
            run.startByte = start;
            run.endByte = end;
#if defined(DEBUG) && DEBUG
            run.styleToken = CodeSyntaxHighlighter::styleToken(token.kind);
#endif
            run.codeTokenKind = token.kind;
            run.foregroundRGBA = CodeSyntaxHighlighter::foregroundRGBA(token.kind);
            run.hasForegroundColor = true;
            runs.push_back(std::move(run));
        }
        line->setTextRuns(std::move(runs));
        code->appendChild(std::move(line));
        trace.lineCompleted();

        if (newline == std::string::npos) break;
        lineStart = newline + 1;
        ++lineIndex;
    } while (lineStart < source_.size());
    trace.finish(language_, source_.size(), tokens.size());
    return code;
}

} // namespace md
