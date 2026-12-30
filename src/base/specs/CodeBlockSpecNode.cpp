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
#include "RenderNodeLayoutSupport.h"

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

    CodeHighlightWindow window;
    window.currentText = code->codeText_;
    size_t lineStart = 0;
    size_t lineIndex = 0;
    size_t tokenIndex = 0;

    // An explicit map can cover an otherwise linear prefix plus a synthetic
    // newline. Only the exact byte-for-byte prefix can borrow an old page.
    size_t linear = sourceOffset_ >= 0 ? source_.size() : 0;
    if (!textSourceRanges_.empty()) {
        linear = 0;
        while (linear < textSourceRanges_.size() && linear < source_.size() && sourceOffset_ >= 0) {
            const auto& range = textSourceRanges_[linear];
            const int start = sourceOffset_ + static_cast<int>(linear);
            if (range.start != start || range.end != start + 1) break;
            ++linear;
        }
    }
    bool borrowed = false;
    bool sameGutter = true;
    const auto* prior = previous_.get();
    if (prior && prior->hasFrozenBlock() && !prior->pages_.empty() && prior->codeText_ &&
        prior->language() == language_ && code->sourceRange().isValid() &&
        code->sourceRange().start == prior->sourceRange().start &&
        prior->children().front()->sourceRange().start == sourceOffset_) {
        const auto prefix = prior->children().prefix();
        const auto end = prior->sealedEnd_;
        // The first unsealed line must still follow the same complete newline.
        if (end && end < source_.size() && end <= linear && source_[end - 1] == '\n' &&
            source_.compare(0, end, *prior->codeText_, 0, end) == 0) {
            const auto& style = RenderNodeLayoutSupport::style(prior->resolvedEnvironment());
            const size_t count = prefix + std::count(source_.begin() + end, source_.end(), '\n') +
                (source_.back() != '\n');
            sameGutter = !style.showsCodeBlockLineNumbers ||
                RenderNodeLayoutSupport::decimalDigitCount(count) ==
                RenderNodeLayoutSupport::decimalDigitCount(prior->children().size());
            window.previousText = prior->codeText_;
            window.byteOffset = end;
            window.lineOffset = prefix;
        }
    }
    const auto tokens = CodeSyntaxHighlighter::tokens(language_, *window.currentText, &window);
    trace.highlighted();
    if (window.previousText) {
        // A worker change or a syntax invalidation can require a full query.
        // In that case compare the old runs before sharing any line pages.
        size_t next = 0;
        bool same = true;
        if (!window.prefixReused) {
            for (size_t i = 0; same && i < window.lineOffset; ++i) {
                const auto* line = prior->children()[i];
                for (const auto& run : line->textRuns()) {
                    if (next >= tokens.size()) { same = false; break; }
                    const auto& token = tokens[next++];
                    if (token.line != i || token.startColumn != run.startByte ||
                        token.endColumn != run.endByte || token.kind != run.codeTokenKind) {
                        same = false;
                        break;
                    }
                }
                if (next < tokens.size() && tokens[next].line <= i) same = false;
            }
        }
        if (same) {
            borrowed = true;
            lineIndex = window.lineOffset;
            tokenIndex = next;
            lineStart = window.byteOffset;
        }
    }
    do {
        if (lineIndex && lineIndex % CodeLinePage::capacity == 0)
            code->sealedEnd_ = lineStart <= linear ? lineStart : 0;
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
            const SourceRange mapped{textSourceRanges_[lineStart].start, textSourceRanges_[lineEnd - 1].end};
            line->setSourceRange(mapped);
            // A synthetic tail can force an explicit byte map for the whole
            // fence. Preserve only lines that cannot use the default mapping.
            bool linear = mapped.isValid() && static_cast<size_t>(mapped.end - mapped.start) == lineEnd - lineStart;
            for (size_t i = lineStart; linear && i < lineEnd; ++i) {
                const auto& range = textSourceRanges_[i];
                const int start = mapped.start + static_cast<int>(i - lineStart);
                linear = range.start == start && range.end == start + 1;
            }
            if (!linear) {
                line->setTextSourceRanges(std::vector<SourceRange>(textSourceRanges_.begin() + lineStart,
                                                                  textSourceRanges_.begin() + lineEnd));
            }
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
    if (borrowed) {
        code->pages_ = prior->pages_;
        if (!sameGutter) {
            // Syntax does not depend on gutter digits. Only detach geometry;
            // measure() validates wrap width before reusing a transaction.
            const auto end = code->sealedEnd_;
            code->detachBlock();
            code->sealedEnd_ = end;
        }
    }
    trace.finish(language_, source_.size(), tokens.size());
    return code;
}

} // namespace md
