//
//  StreamMarkdownDocument.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "StreamMarkdownDocument.h"
#include "DiagnosticTimer.h"
#include "DiagnosticTrace.h"

#include "SyntaxNode.h"
#include "FenceCodeSyntaxNode.h"
#include "RenderDocumentBuilder.h"

#include <algorithm>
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

bool orderedTopLevelBlocks(const std::shared_ptr<const SyntaxNode>& root, size_t contentSize, std::string& reason) {
    if (!root || root->mChildren.empty()) {
        reason = "non-reusable-top-level-ast:empty-root";
        diagnostics::astReuseRejected(reason);
        return false;
    }
    int previousEnd = -1;
    for (size_t index = 0; index < root->mChildren.size(); ++index) {
        const auto& child = root->mChildren[index];
        if (!child) {
            reason = "non-reusable-top-level-ast:null-child-" + std::to_string(index);
            diagnostics::astReuseRejected(reason);
            return false;
        }
        const SourceRange range = child->getSourceRange();
        if (!range.isValid() || range.start < previousEnd || static_cast<size_t>(range.end) > contentSize) {
            reason = "non-reusable-top-level-ast:invalid-range-" + child->getName() + "-" + std::to_string(index) + "-" + std::to_string(range.start) + ":" + std::to_string(range.end) + "-of-" + std::to_string(contentSize);
            diagnostics::astReuseRejected(reason);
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
    const auto* code = dynamic_cast<const FenceCodeSyntaxNode*>(block.get());
    if (!code || code->openingFenceStart() < 0) return contentStart;
    return sourceLineStart(content, static_cast<size_t>(code->openingFenceStart()));
}

// The parser remains authoritative for the opener and the unfinished tail.
// Only resume literal, unindented top-level fences at a parser-confirmed LF.
// Keep one complete nonempty line before the potentially incomplete line, so
// md4c still sees the real context for synthetic line endings and closers.
struct FenceTail {
    size_t headerEnd = 0;
    size_t resume = 0;
    size_t children = 0;
};

FenceTail fenceTail(const std::string& source, const std::shared_ptr<SyntaxNode>& block, size_t start) {
    const auto* code = dynamic_cast<const FenceCodeSyntaxNode*>(block.get());
    if (!code || code->openingFenceStart() < 0 || start >= source.size() ||
        (source[start] != '~' && source[start] != '`') ||
        code->getSourceRange().end != static_cast<int>(source.size()) || code->mChildren.size() < 8)
        return {};
    const auto header = source.find('\n', start);
    if (header == std::string::npos || header + 1 >= source.size() ||
        source.find('\r', start) != std::string::npos || source.find('\0', start) != std::string::npos)
        return {};
    const auto& nodes = code->mChildren;
    if (nodes.front()->getSourceRange().start != static_cast<int>(header + 1)) return {};
    const auto last = source.rfind('\n');
    for (size_t i = nodes.size() - 1; i > 0; --i) {
        const auto begin = nodes[i]->getSourceRange().start;
        if (begin <= static_cast<int>(header + 1) || static_cast<size_t>(begin) >= last) continue;
        if (source[begin - 1] != '\n' || source[begin] == '\n' || nodes[i]->textSourceIsAtomic() ||
            nodes[i - 1]->getSourceRange().end != begin) continue;
        return {header + 1, static_cast<size_t>(begin), i};
    }
    return {};
}

} // namespace

StreamParsedDocument StreamMarkdownDocument::prepare(const std::string& content, RenderDocumentBuilder& builder) {
    const DiagnosticTimer start;
#if defined(DEBUG) && DEBUG
    StreamParseProfile attempted;
#endif
    std::string fallbackReason;
    if (canParseIncrementally(content, builder, fallbackReason)) {
        StreamParsedDocument incremental = parseIncrementally(content, builder);
        if (incremental.ready()) {
#if defined(DEBUG) && DEBUG
            incremental.profile.parseNanoseconds = start.elapsedNanoseconds();
#endif
            incremental.source_ = builder.parsedSourceSnapshot();
            incremental.preparedFrom_ = baselineRoot_;
            incremental.stableCount_ = incremental.profile.reusedAstBlockCount;
            return incremental;
        }
#if defined(DEBUG) && DEBUG
        attempted = incremental.profile;
#endif
        fallbackReason = incremental.profile.fallbackReason.empty() ? "incremental-parse-invalid" : incremental.profile.fallbackReason;
    }
    const StreamParseMode mode = baselineRoot_ && !fallbackReason.empty() ? StreamParseMode::FullFallback : StreamParseMode::Full;
    auto document = parseFull(content, builder, mode, std::move(fallbackReason));
#if defined(DEBUG) && DEBUG
    document.profile.parserNanoseconds += attempted.parserNanoseconds;
    document.profile.astCloneNanoseconds += attempted.astCloneNanoseconds;
    document.profile.snapshotNanoseconds += attempted.snapshotNanoseconds;
    document.profile.parseNanoseconds = start.elapsedNanoseconds();
#endif
    document.source_ = builder.parsedSourceSnapshot();
    return document;
}

StreamParsedDocument StreamMarkdownDocument::parseFull(const std::string& content, RenderDocumentBuilder& builder, StreamParseMode mode, std::string fallbackReason) const {
    const DiagnosticTimer start;
    builder.parse(content);
    const uint64_t parserNanoseconds = start.elapsedNanoseconds();
    StreamParsedDocument document;
    document.content = content;
#if defined(DEBUG) && DEBUG
    document.profile.parserNanoseconds = parserNanoseconds;
#endif
    document.parserGeneration = builder.parserGeneration();
    document.root = builder.parsedRootNode();
    if (document.root) document.root->snapshotBuildParams(builder.buildParam());
    const DiagnosticTimer snapshotStart;
    document.snapshot = StreamDocumentSnapshot::capture(content, document.root);
#if defined(DEBUG) && DEBUG
    document.profile.snapshotNanoseconds = snapshotStart.elapsedNanoseconds();
#endif
    document.profile.mode = mode;
    document.profile.inputBytes = content.size();
    document.profile.parsedBytes = content.size();
    document.profile.blockCount = document.snapshot.blocks().size();
#if defined(DEBUG) && DEBUG
    document.profile.parseNanoseconds = start.elapsedNanoseconds();
#endif
    document.profile.fallbackReason = std::move(fallbackReason);
    return document;
}

StreamParsedDocument StreamMarkdownDocument::parseIncrementally(const std::string& content, RenderDocumentBuilder& builder) const {
    const DiagnosticTimer start;
    StreamParsedDocument document;
    document.content = content;
    document.profile.inputBytes = content.size();
    if (content == *baselineContent_) {
        document.parserGeneration = builder.parserGeneration();
        const DiagnosticTimer cloneStart;
        document.root = baselineRoot_->cloneWithBuildParam(builder.buildParam());
#if defined(DEBUG) && DEBUG
        document.profile.astCloneNanoseconds = cloneStart.elapsedNanoseconds();
#endif
        const DiagnosticTimer snapshotStart;
        document.snapshot = baselineSnapshot_;
#if defined(DEBUG) && DEBUG
        document.profile.snapshotNanoseconds = snapshotStart.elapsedNanoseconds();
#endif
        document.profile.mode = StreamParseMode::Reused;
        document.profile.blockCount = baselineSnapshot_.blocks().size();
        document.profile.reusedAstBlockCount = document.profile.blockCount;
#if defined(DEBUG) && DEBUG
        document.profile.parseNanoseconds = start.elapsedNanoseconds();
#endif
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
    if (!mutableRange.isValid() || mutableRange.start < 0 || static_cast<size_t>(mutableRange.start) > baselineContent_->size()) {
        document.profile.fallbackReason = "invalid-mutable-block-range";
        return document;
    }
    size_t fragmentStart = reusableBlockCount == 0 ? 0 : sourceLineStart(content, static_cast<size_t>(mutableRange.start));
    if (reusableBlockCount != 0) fragmentStart = fencedBlockStart(content, baselineRoot_->mChildren.back(), fragmentStart);
    if (reusableBlockCount != 0 && static_cast<size_t>(baselineRoot_->mChildren[reusableBlockCount - 1]->getSourceRange().end) > fragmentStart) {
        document.profile.fallbackReason = "incremental-tail-overlaps-prefix";
        return document;
    }
    const auto& previousMutableBlock = baselineRoot_->mChildren.back();
    const auto tail = fenceTail(*baselineContent_, previousMutableBlock, fragmentStart);
    std::string fragment;
    if (tail.children) {
        fragment.reserve(tail.headerEnd - fragmentStart + content.size() - tail.resume);
        fragment.append(content, fragmentStart, tail.headerEnd - fragmentStart);
        fragment.append(content, tail.resume, std::string::npos);
    } else {
        fragment.assign(content, fragmentStart, std::string::npos);
    }
    const DiagnosticTimer parserStart;
    builder.parse(fragment);
#if defined(DEBUG) && DEBUG
    document.profile.parserNanoseconds = parserStart.elapsedNanoseconds();
#endif
    std::shared_ptr<SyntaxNode> suffixRoot = builder.parsedRootNode();
    if (!suffixRoot || suffixRoot->mChildren.empty()) {
        document.profile.fallbackReason = "empty-incremental-tail";
        return document;
    }
    suffixRoot->snapshotBuildParams(builder.buildParam());
    if (!previousMutableBlock) {
        document.profile.fallbackReason = "missing-mutable-block";
        return document;
    }
    const bool mutableParagraphReclassified = previousMutableBlock->getName() == "p" && suffixRoot->mChildren.front()->getName() != "p";
    if (suffixRoot->mChildren.front()->getName() != previousMutableBlock->getName() && !mutableParagraphReclassified) {
        document.profile.fallbackReason = "mutable-block-syntax-changed";
        return document;
    }
    const size_t skipped = tail.resume - tail.headerEnd;
    suffixRoot->shiftSourceRanges(static_cast<int>(fragmentStart + skipped));
    if (tail.children) {
        const auto code = std::dynamic_pointer_cast<FenceCodeSyntaxNode>(suffixRoot->mChildren.front());
        if (!code || code->mAttributes != previousMutableBlock->mAttributes || code->mChildren.empty() ||
            code->mChildren.front()->getSourceRange().start != static_cast<int>(tail.resume)) {
            document.profile.fallbackReason = "fence-resume-mismatch";
            return document;
        }
        code->setOpeningFenceStart(static_cast<const FenceCodeSyntaxNode&>(*previousMutableBlock).openingFenceStart());
        // Children have mutable parents. Clone the stable syntax records, retaining
        // their IDs, and fix only the suffix paths after the splice.
        std::vector<std::shared_ptr<SyntaxNode>> lines;
        lines.reserve(tail.children + code->mChildren.size());
        for (size_t i = 0; i < tail.children; ++i)
            lines.push_back(previousMutableBlock->mChildren[i]->cloneWithBuildParam(builder.buildParam()));
        lines.insert(lines.end(), code->mChildren.begin(), code->mChildren.end());
        code->replaceChildren(std::move(lines));
        code->finalizeSubtreeIdentity("0." + std::to_string(reusableBlockCount), tail.children);
    }
    std::vector<std::shared_ptr<SyntaxNode>> children;
    children.reserve(reusableBlockCount + suffixRoot->mChildren.size());
    const DiagnosticTimer cloneStart;
    for (size_t index = 0; index < reusableBlockCount; ++index) {
        children.push_back(baselineRoot_->mChildren[index]->cloneWithBuildParam(builder.buildParam()));
    }
#if defined(DEBUG) && DEBUG
    document.profile.astCloneNanoseconds = cloneStart.elapsedNanoseconds();
#endif
    children.insert(children.end(), suffixRoot->mChildren.begin(), suffixRoot->mChildren.end());
    suffixRoot->replaceChildren(std::move(children));
    suffixRoot->finalizeSubtreeIdentity("0", reusableBlockCount + (tail.children ? 1 : 0));
    document.parserGeneration = builder.parserGeneration();
    document.root = std::move(suffixRoot);
    if (!orderedTopLevelBlocks(document.root, content.size(), document.profile.fallbackReason)) {
        document.root.reset();
        return document;
    }
    const DiagnosticTimer snapshotStart;
    document.snapshot = StreamDocumentSnapshot::capture(content, document.root, &baselineSnapshot_, reusableBlockCount);
#if defined(DEBUG) && DEBUG
    document.profile.snapshotNanoseconds = snapshotStart.elapsedNanoseconds();
#endif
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
#if defined(DEBUG) && DEBUG
    document.profile.parseNanoseconds = start.elapsedNanoseconds();
#endif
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
    if (!startsWith(content, *baselineContent_)) {
        reason = "non-append-update";
        return false;
    }
    if (content != *baselineContent_ && baselineRoot_->mChildren.size() < 2 &&
        (baselineRoot_->mChildren.empty() || !fenceTail(*baselineContent_, baselineRoot_->mChildren.front(), 0).children)) {
        reason = "no-stable-block-prefix";
        return false;
    }
    // A newly arrived display-math closer can absorb preceding Markdown
    // blocks, including lists and blank lines. Reparse these documents until
    // parser-confirmed unresolved delimiter ranges can bound the mutable tail.
    if (builder.parserExtensions().isFeatureGateEnabled(MarkdownExtensionId::LatexMathSpans) &&
        (content.find("$$") != std::string::npos || content.find("\\[") != std::string::npos)) {
        reason = "cross-block-math-delimiter";
        return false;
    }
    if (containsReferenceDefinition(content)) {
        reason = "cross-block-reference-definition";
        return false;
    }
    if (!orderedTopLevelBlocks(baselineRoot_, baselineContent_->size(), reason)) return false;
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
    const bool sameSource = document.source_ && *document.source_ == document.content;
    auto baselineContent = sameSource ? document.source_ : std::make_shared<const std::string>(document.content);
    StreamDocumentSnapshot baselineSnapshot = document.snapshot;
    std::shared_ptr<SyntaxNode> baselineRoot;
    try {
        // Only a prefix cloned from this exact private baseline is eligible.
        // A delayed commit after another publication must copy its own tree.
        const size_t count = document.stableCount_;
        const auto& blocks = document.root->mChildren;
        const bool reuse = count && sameSource && baselineRoot_ && document.preparedFrom_.lock() == baselineRoot_ &&
            document.parserGeneration == baselineParserGeneration_ && count <= blocks.size() &&
            count <= baselineRoot_->mChildren.size() && prefixMatches(document.snapshot, baselineSnapshot_, count);
        baselineRoot = document.root->cloneShell(nullptr);
        // Private top-level blocks stay detached. Never reparent a shared node.
        // cloneWithBuildParam restores all links on the mutable builder copy.
        for (size_t i = 0; i < blocks.size(); ++i) {
            baselineRoot->mChildren.push_back(reuse && i < count ? baselineRoot_->mChildren[i] : blocks[i]->clone());
        }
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
    baselineContent_.reset();
    baselineRoot_.reset();
    baselineSnapshot_ = StreamDocumentSnapshot();
    baselineParserGeneration_ = 0;
}

} // namespace md
