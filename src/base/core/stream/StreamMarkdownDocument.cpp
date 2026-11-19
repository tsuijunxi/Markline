//
//  StreamMarkdownDocument.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "StreamMarkdownDocument.h"
#include "DiagnosticTimer.h"

#include "SyntaxNode.h"
#include "RenderDocumentBuilder.h"

#include <algorithm>
#include <cstdio>
#include <utility>
#include <vector>

namespace md {
namespace {

bool startsWith(const std::string& value, const std::string& prefix) {
    return value.size() >= prefix.size() && value.compare(0, prefix.size(), prefix) == 0;
}

bool containsReferenceDefinition(const std::string& content) {
    // Definitions are document-scoped, including those inside lists and quotes.
    // False positives only cost a full parse; do not duplicate Markdown grammar here.
    return content.find("]:") != std::string::npos;
}

bool orderedTopLevelBlocks(const std::shared_ptr<SyntaxNode>& root, size_t contentSize, std::string& reason) {
    if (!root || root->mChildren.empty()) {
        reason = "non-reusable-top-level-ast:empty-root";
#if MARKLINE_DEBUG_DIAGNOSTICS && defined(MARKLINE_ENABLE_DIAGNOSTIC_LOGS) && MARKLINE_ENABLE_DIAGNOSTIC_LOGS
        std::fprintf(stderr, "[MarklineStream] astReuseRejected reason=empty-root\n");
#endif
        return false;
    }
    int previousEnd = -1;
    for (size_t index = 0; index < root->mChildren.size(); ++index) {
        const auto& child = root->mChildren[index];
        if (!child) {
            reason = "non-reusable-top-level-ast:null-child-" + std::to_string(index);
#if MARKLINE_DEBUG_DIAGNOSTICS && defined(MARKLINE_ENABLE_DIAGNOSTIC_LOGS) && MARKLINE_ENABLE_DIAGNOSTIC_LOGS
            std::fprintf(stderr, "[MarklineStream] astReuseRejected reason=null-child index=%zu\n", index);
#endif
            return false;
        }
        const SourceRange range = child->getSourceRange();
        if (!range.isValid() || range.start < previousEnd || static_cast<size_t>(range.end) > contentSize) {
            reason = "non-reusable-top-level-ast:invalid-range-" + child->getName() + "-" + std::to_string(index) + "-" + std::to_string(range.start) + ":" + std::to_string(range.end) + "-of-" + std::to_string(contentSize);
#if MARKLINE_DEBUG_DIAGNOSTICS && defined(MARKLINE_ENABLE_DIAGNOSTIC_LOGS) && MARKLINE_ENABLE_DIAGNOSTIC_LOGS
            std::fprintf(stderr, "[MarklineStream] astReuseRejected reason=invalid-range index=%zu name=%s start=%d end=%d previousEnd=%d contentBytes=%zu\n", index, child->getName().c_str(), range.start, range.end, previousEnd, contentSize);
            std::fflush(stderr);
#endif
            return false;
        }
        previousEnd = range.end;
    }
    return true;
}

bool prefixMatches(const StreamDocumentSnapshot& current, const StreamDocumentSnapshot& previous, size_t count) {
    if (current.blocks().size() < count || previous.blocks().size() < count) return false;
    for (size_t index = 0; index < count; ++index) if (!(current.blocks()[index] == previous.blocks()[index])) return false;
    return true;
}

size_t sourceLineStart(const std::string& content, size_t offset) {
    if (offset == 0 || content.empty()) return 0;
    const size_t bounded = std::min(offset, content.size());
    const size_t newline = content.find_last_of("\r\n", bounded - 1);
    return newline == std::string::npos ? 0 : newline + 1;
}

size_t fencedBlockStart(const std::string& content, const std::shared_ptr<SyntaxNode>& block, size_t contentStart) {
    if (!block || block->getName() != "fence_code" || contentStart == 0) return contentStart;
    const auto fence = block->mAttributes.find("fence-char");
    if (fence == block->mAttributes.end() || fence->second.empty()) return contentStart;
    size_t openingEnd = contentStart;
    if (openingEnd > 0 && content[openingEnd - 1] == '\n') --openingEnd;
    if (openingEnd > 0 && content[openingEnd - 1] == '\r') --openingEnd;
    const size_t openingStart = sourceLineStart(content, openingEnd);
    size_t cursor = openingStart;
    size_t indentation = 0;
    while (cursor < openingEnd && content[cursor] == ' ' && indentation < 4) {
        ++cursor;
        ++indentation;
    }
    if (indentation > 3) return contentStart;
    const char marker = fence->second.front();
    size_t markerCount = 0;
    while (cursor < openingEnd && content[cursor] == marker) {
        ++cursor;
        ++markerCount;
    }
    return markerCount >= 3 ? openingStart : contentStart;
}

} // namespace

StreamParsedDocument StreamMarkdownDocument::prepare(const std::string& content, RenderDocumentBuilder& builder) {
    const DiagnosticTimer start;
    StreamParseProfile attempted;
    std::string fallbackReason;
    if (canParseIncrementally(content, builder, fallbackReason)) {
        StreamParsedDocument incremental = parseIncrementally(content, builder);
        if (incremental.ready()) {
            incremental.profile.parseNanoseconds = start.elapsedNanoseconds();
            return incremental;
        }
        attempted = incremental.profile;
        fallbackReason = incremental.profile.fallbackReason.empty() ? "incremental-parse-invalid" : incremental.profile.fallbackReason;
    }
    const StreamParseMode mode = baselineRoot_ && !fallbackReason.empty() ? StreamParseMode::FullFallback : StreamParseMode::Full;
    auto document = parseFull(content, builder, mode, std::move(fallbackReason));
    document.profile.parserNanoseconds += attempted.parserNanoseconds;
    document.profile.astCloneNanoseconds += attempted.astCloneNanoseconds;
    document.profile.snapshotNanoseconds += attempted.snapshotNanoseconds;
    document.profile.parseNanoseconds = start.elapsedNanoseconds();
    return document;
}

StreamParsedDocument StreamMarkdownDocument::parseFull(const std::string& content, RenderDocumentBuilder& builder, StreamParseMode mode, std::string fallbackReason) const {
    const DiagnosticTimer start;
    builder.parse(content);
    const uint64_t parserNanoseconds = start.elapsedNanoseconds();
    StreamParsedDocument document;
    document.content = content;
    document.profile.parserNanoseconds = parserNanoseconds;
    document.parserGeneration = builder.parserGeneration();
    document.root = builder.parsedRootNode();
    if (document.root) document.root->snapshotBuildParams(builder.buildParam());
    const DiagnosticTimer snapshotStart;
    document.snapshot = StreamDocumentSnapshot::capture(content, document.root);
    document.profile.snapshotNanoseconds = snapshotStart.elapsedNanoseconds();
    document.profile.mode = mode;
    document.profile.inputBytes = content.size();
    document.profile.parsedBytes = content.size();
    document.profile.blockCount = document.snapshot.blocks().size();
    document.profile.parseNanoseconds = start.elapsedNanoseconds();
    document.profile.fallbackReason = std::move(fallbackReason);
    return document;
}

StreamParsedDocument StreamMarkdownDocument::parseIncrementally(const std::string& content, RenderDocumentBuilder& builder) const {
    const DiagnosticTimer start;
    StreamParsedDocument document;
    document.content = content;
    document.profile.inputBytes = content.size();
    if (content == baselineContent_) {
        document.parserGeneration = builder.parserGeneration();
        const DiagnosticTimer cloneStart;
        document.root = baselineRoot_->cloneWithBuildParam(builder.buildParam());
        document.profile.astCloneNanoseconds = cloneStart.elapsedNanoseconds();
        const DiagnosticTimer snapshotStart;
        document.snapshot = baselineSnapshot_;
        document.profile.snapshotNanoseconds = snapshotStart.elapsedNanoseconds();
        document.profile.mode = StreamParseMode::Reused;
        document.profile.blockCount = baselineSnapshot_.blocks().size();
        document.profile.reusedAstBlockCount = document.profile.blockCount;
        document.profile.parseNanoseconds = start.elapsedNanoseconds();
        builder.adoptParsedRootNode(document.root, document.content);
        return document;
    }

    const size_t previousBlockCount = baselineRoot_->mChildren.size();
    if (previousBlockCount == 0) {
        document.profile.fallbackReason = "missing-published-block";
        return document;
    }
    const size_t reusableBlockCount = previousBlockCount - 1;
    const SourceRange mutableRange = baselineRoot_->mChildren.back()->getSourceRange();
    if (!mutableRange.isValid() || mutableRange.start < 0 || static_cast<size_t>(mutableRange.start) > baselineContent_.size()) {
        document.profile.fallbackReason = "invalid-mutable-block-range";
        return document;
    }
    size_t fragmentStart = reusableBlockCount == 0 ? 0 : sourceLineStart(content, static_cast<size_t>(mutableRange.start));
    if (reusableBlockCount != 0) fragmentStart = fencedBlockStart(content, baselineRoot_->mChildren.back(), fragmentStart);
    if (reusableBlockCount != 0 && static_cast<size_t>(baselineRoot_->mChildren[reusableBlockCount - 1]->getSourceRange().end) > fragmentStart) {
        document.profile.fallbackReason = "incremental-tail-overlaps-prefix";
        return document;
    }
    const std::string fragment = content.substr(fragmentStart);
    const DiagnosticTimer parserStart;
    builder.parse(fragment);
    document.profile.parserNanoseconds = parserStart.elapsedNanoseconds();
    std::shared_ptr<SyntaxNode> suffixRoot = builder.parsedRootNode();
    if (!suffixRoot || suffixRoot->mChildren.empty()) {
        document.profile.fallbackReason = "empty-incremental-tail";
        return document;
    }
    suffixRoot->snapshotBuildParams(builder.buildParam());
    const std::shared_ptr<SyntaxNode>& previousMutableBlock = baselineRoot_->mChildren.back();
    if (!previousMutableBlock) {
        document.profile.fallbackReason = "missing-mutable-block";
        return document;
    }
    const bool mutableParagraphReclassified = previousMutableBlock->getName() == "p" && suffixRoot->mChildren.front()->getName() != "p";
    if (suffixRoot->mChildren.front()->getName() != previousMutableBlock->getName() && !mutableParagraphReclassified) {
        document.profile.fallbackReason = "mutable-block-syntax-changed";
        return document;
    }
    suffixRoot->shiftSourceRanges(static_cast<int>(fragmentStart));
    std::vector<std::shared_ptr<SyntaxNode>> children;
    children.reserve(reusableBlockCount + suffixRoot->mChildren.size());
    const DiagnosticTimer cloneStart;
    for (size_t index = 0; index < reusableBlockCount; ++index) {
        children.push_back(baselineRoot_->mChildren[index]->cloneWithBuildParam(builder.buildParam()));
    }
    document.profile.astCloneNanoseconds = cloneStart.elapsedNanoseconds();
    children.insert(children.end(), suffixRoot->mChildren.begin(), suffixRoot->mChildren.end());
    suffixRoot->replaceChildren(std::move(children));
    suffixRoot->finalizeSubtreeIdentity("0", reusableBlockCount);
    document.parserGeneration = builder.parserGeneration();
    document.root = std::move(suffixRoot);
    if (!orderedTopLevelBlocks(document.root, content.size(), document.profile.fallbackReason)) {
        document.root.reset();
        return document;
    }
    const DiagnosticTimer snapshotStart;
    document.snapshot = StreamDocumentSnapshot::capture(content, document.root, &baselineSnapshot_, reusableBlockCount);
    document.profile.snapshotNanoseconds = snapshotStart.elapsedNanoseconds();
    if (document.snapshot.nodeCount() > builder.parserLimits().maxNodeCount) {
        document.root.reset();
        document.profile.fallbackReason = "incremental-node-budget-exceeded";
        return document;
    }
    if (!prefixMatches(document.snapshot, baselineSnapshot_, reusableBlockCount)) {
        document.root.reset();
        document.profile.fallbackReason = "stable-prefix-validation-failed";
        return document;
    }
    document.profile.mode = StreamParseMode::Incremental;
    document.profile.parsedBytes = fragment.size();
    document.profile.blockCount = document.snapshot.blocks().size();
    document.profile.reusedAstBlockCount = reusableBlockCount;
    document.profile.parseNanoseconds = start.elapsedNanoseconds();
    builder.adoptParsedRootNode(document.root, document.content);
    return document;
}

bool StreamMarkdownDocument::canParseIncrementally(const std::string& content, const RenderDocumentBuilder& builder, std::string& reason) const {
    if (!baselineRoot_) return false;
    if (builder.parserGeneration() != baselineParserGeneration_) {
        reason = "parser-configuration-changed";
        return false;
    }
    if (content.size() > builder.parserLimits().maxInputBytes) {
        reason = "document-byte-budget-exceeded";
        return false;
    }
    if (!startsWith(content, baselineContent_)) {
        reason = "non-append-update";
        return false;
    }
    if (content != baselineContent_ && baselineRoot_->mChildren.size() < 2) {
        reason = "no-stable-block-prefix";
        return false;
    }
    // A newly arrived display-math closer can absorb preceding Markdown
    // blocks, including lists and blank lines. Reparse these documents until
    // parser-confirmed unresolved delimiter ranges can bound the mutable tail.
    if (content.find("$$") != std::string::npos || content.find("\\[") != std::string::npos) {
        reason = "cross-block-math-delimiter";
        return false;
    }
    if (containsReferenceDefinition(content)) {
        reason = "cross-block-reference-definition";
        return false;
    }
    if (!orderedTopLevelBlocks(baselineRoot_, baselineContent_.size(), reason)) return false;
    return true;
}

bool StreamMarkdownDocument::commit(const StreamParsedDocument& document) {
    if (!document.ready()) return false;
    if (document.root->mChildren.empty()) {
        if (document.content.find_first_not_of(" \t\r\n") != std::string::npos) return false;
    } else {
        std::string reason;
        if (!orderedTopLevelBlocks(document.root, document.content.size(), reason)) return false;
    }
    // Finish allocating before replacing any part of the committed baseline.
    std::string baselineContent = document.content;
    StreamDocumentSnapshot baselineSnapshot = document.snapshot;
    std::shared_ptr<SyntaxNode> baselineRoot;
    try {
        baselineRoot = document.root->clone();
    } catch (const UnsupportedSyntaxNodeClone&) {
        reset();
        return false;
    }
    baselineContent_.swap(baselineContent);
    baselineRoot_ = std::move(baselineRoot);
    baselineSnapshot_ = std::move(baselineSnapshot);
    baselineParserGeneration_ = document.parserGeneration;
    return true;
}

void StreamMarkdownDocument::reset() {
    baselineContent_.clear();
    baselineRoot_.reset();
    baselineSnapshot_ = StreamDocumentSnapshot();
    baselineParserGeneration_ = 0;
}

} // namespace md
