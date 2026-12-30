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
#include "TableSyntaxNode.h"
#include "TbodySyntaxNode.h"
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
struct BlockTail {
    size_t headerEnd = 0;
    size_t resume = 0;
    size_t children = 0;
};

BlockTail fenceTail(const std::string& source, const std::shared_ptr<SyntaxNode>& block, size_t start) {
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

// Resume only a top-level pipe table. Feed the original header,
// delimiter and two trailing rows back to md4c so it owns column alignment,
// incomplete cells, table termination and any following Markdown.
BlockTail tableTail(const std::string& source, const std::shared_ptr<SyntaxNode>& block, size_t start) {
    if (!dynamic_cast<const TableSyntaxNode*>(block.get()) || block->mChildren.size() != 2 ||
        !dynamic_cast<const TbodySyntaxNode*>(block->mChildren[1].get()) ||
        start >= source.size() || source[start] != '|') return {};
    const auto& rows = block->mChildren[1]->mChildren;
    // md4c may suppress sparse tables above 32 columns using a whole-table
    // density check. A suffix cannot reproduce that decision.
    const auto columns = block->mAttributes.find("col_count");
    if (rows.size() < 8 || !rows.front() || rows.front()->mChildren.empty() ||
        rows.front()->mChildren.size() > 32 || columns == block->mAttributes.end() ||
        columns->second != std::to_string(rows.front()->mChildren.size())) return {};
    const auto first = source.find('\n', start);
    if (first == std::string::npos || first + 1 >= source.size() || source[first + 1] != '|') return {};
    const auto delimiter = source.find('\n', first + 1);
    if (delimiter == std::string::npos) return {};
    size_t pos = delimiter + 1;
    const size_t count = rows.size() - 2;
    for (size_t i = 0; i <= count; ++i) {
        if (!rows[i] || pos >= source.size() || source[pos] != '|') return {};
        const auto end = source.find('\n', pos);
        const auto range = rows[i]->getSourceRange();
        if (end == std::string::npos || !range.isValid() || range.start < static_cast<int>(pos) ||
            range.end > static_cast<int>(end)) return {};
        if (i < count) pos = end + 1;
    }
    // md4c resolves pipe cells a row at a time. Permit UTF-8, emphasis,
    // code and links. Retain the full parser for HTML, images, TeX, escapes
    // and controls that could create an opaque span across this splice.
    for (size_t i = start; i < pos; ++i) {
        const unsigned char c = source[i];
        if (c == '<' || c == '>' || c == '!' || c == '$' || c == '\\' || c == 127 ||
            (c < 32 && c != '\n' && c != '\t' && !(c == '\r' && i + 1 < pos && source[i + 1] == '\n')))
            return {};
    }
    return {delimiter + 1, pos, count};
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
    const auto table = tableTail(*baselineContent_, previousMutableBlock, fragmentStart);
    const auto tail = table.children ? table : fenceTail(*baselineContent_, previousMutableBlock, fragmentStart);
    if (!reusableBlockCount && !tail.children) {
        document.profile.fallbackReason = "no-safe-resume-point";
        return document;
    }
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
    if (table.children) {
        const auto& next = suffixRoot->mChildren.front();
        if (!dynamic_cast<TableSyntaxNode*>(next.get()) || next->mChildren.size() != 2 || !next->mChildren[0] ||
            !dynamic_cast<TbodySyntaxNode*>(next->mChildren[1].get())) {
            document.profile.fallbackReason = "table-resume-shape";
            return document;
        }
        const auto& body = next->mChildren[1];
        const auto& oldRows = previousMutableBlock->mChildren[1]->mChildren;
        if (body->mChildren.empty() || !body->mChildren.front() ||
            body->mChildren.front()->getSourceRange().start != oldRows[table.children]->getSourceRange().start ||
            !next->mAttributes.count("col_count") || !previousMutableBlock->mAttributes.count("col_count") ||
            next->mAttributes.at("col_count") != previousMutableBlock->mAttributes.at("col_count")) {
            document.profile.fallbackReason = "table-resume-boundary";
            return document;
        }
        next->mChildren.front()->shiftSourceRanges(-static_cast<int>(skipped));
        std::vector<std::shared_ptr<SyntaxNode>> rows;
        rows.reserve(table.children + body->mChildren.size());
        for (size_t i = 0; i < table.children; ++i)
            rows.push_back(oldRows[i]->cloneWithBuildParam(builder.buildParam()));
        rows.insert(rows.end(), body->mChildren.begin(), body->mChildren.end());
        next->mAttributes["body_row_count"] = std::to_string(rows.size());
        body->replaceChildren(std::move(rows));
        document.resumedTableRows_ = table.children;
        const auto path = "0." + std::to_string(reusableBlockCount);
        body->finalizeSubtreeIdentity(path + ".1", table.children);
        next->mChildren.front()->finalizeSubtreeIdentity(path + ".0");
        next->finalizeSubtreeIdentity(path, 2);
    } else if (tail.children) {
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
    if (!document.snapshot.matchesPrefix(baselineSnapshot_, reusableBlockCount)) {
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
        (baselineRoot_->mChildren.empty() || (!fenceTail(*baselineContent_, baselineRoot_->mChildren.front(), 0).children &&
         !dynamic_cast<const TableSyntaxNode*>(baselineRoot_->mChildren.front().get())))) {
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
        const bool exactBase = sameSource && baselineRoot_ && document.preparedFrom_.lock() == baselineRoot_ &&
            document.parserGeneration == baselineParserGeneration_ && count <= blocks.size() &&
            count <= baselineRoot_->mChildren.size() && document.snapshot.matchesPrefix(baselineSnapshot_, count);
        const bool reuse = count && exactBase;
        baselineRoot = document.root->cloneShell(nullptr);
        // Private top-level blocks stay detached. Never reparent a shared node.
        // cloneWithBuildParam restores all links on the mutable builder copy.
        for (size_t i = 0; i < blocks.size(); ++i) {
            if (reuse && i < count) {
                baselineRoot->mChildren.push_back(baselineRoot_->mChildren[i]);
                continue;
            }
            const auto& block = blocks[i];
            // Baseline rows are detached just like top-level blocks. Never
            // reparent shared rows. A mutable clone reconstructs parent links.
            if (!dynamic_cast<TableSyntaxNode*>(block.get()) || block->mChildren.size() != 2 ||
                !block->mChildren[0] || !dynamic_cast<TbodySyntaxNode*>(block->mChildren[1].get())) {
                baselineRoot->mChildren.push_back(block->clone());
                continue;
            }
            auto table = block->cloneShell(nullptr);
            table->addChild(block->mChildren[0]->clone());
            const auto& rows = block->mChildren[1]->mChildren;
            auto body = block->mChildren[1]->cloneShell(nullptr);
            const SyntaxNode* oldBody = nullptr;
            if (exactBase && i == count && document.resumedTableRows_ && i < baselineRoot_->mChildren.size()) {
                const auto& old = baselineRoot_->mChildren[i];
                if (old && old->mChildren.size() == 2)
                    oldBody = dynamic_cast<const TbodySyntaxNode*>(old->mChildren[1].get());
            }
            for (size_t j = 0; j < rows.size(); ++j) {
                const auto& row = rows[j];
                if (oldBody && j < document.resumedTableRows_ && j < oldBody->mChildren.size() &&
                    row && oldBody->mChildren[j] && TableSyntaxNode::canShareRow(*row, *oldBody->mChildren[j]))
                    body->mChildren.push_back(oldBody->mChildren[j]);
                else body->mChildren.push_back(row ? row->clone() : nullptr);
            }
            table->addChild(body);
            baselineRoot->mChildren.push_back(std::move(table));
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
