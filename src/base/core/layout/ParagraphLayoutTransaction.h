//
//  ParagraphLayoutTransaction.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "ParagraphLayout.h"
#include "FontFallbackRuntime.h"
#include "GenerationObserverRegistry.h"
#include "TextPublicationOutcome.h"
#include "Constants.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace md {

enum class ParagraphLayoutTransactionState {
    Pending,
    Running,
    Completed,
    Cancelled,
    Reused
};

enum class ParagraphLayoutTransactionIssueKind {
    MissingTextRun,
    MissingWidth,
    MissingOrderingContract,
    MissingGlyphBuffer,
    MissingLineCandidates,
    CancelledTransactionUsed,
    GenerationMismatch,
    InvalidSourceRangeOrder
};

struct ParagraphLayoutTransactionRequest {
    std::string transactionId;
    std::vector<InlineItem> items;
    std::string fontFamily;
    int fontStyle = 0;
    int fontSize = 0;
    double maxWidth = 0.0;
    double lineHeight = 0.0;
    Align align = Align::Natural;
    bool wrapLines = true;
    double tabWidth = 0.0;
    size_t generation = 1;
    uint64_t fontGeneration = 0;
    std::string providerReceiptDigest;
    ParagraphLayoutTransactionState state = ParagraphLayoutTransactionState::Pending;
    bool allowCacheReuse = true;
    bool cacheResult = true;

    SourceRange sourceRange() const;
    // Process-local opaque binary key; not a diagnostic or persistence format.
    std::string cacheIdentity() const;
    // Builds the same identity in its runtime namespace using one output buffer.
    std::string cacheIdentityInNamespace(const std::string& prefix) const;
};

struct ParagraphLayoutTransactionIssue {
    ParagraphLayoutTransactionIssueKind kind = ParagraphLayoutTransactionIssueKind::MissingTextRun;
    IssueSeverity severity = IssueSeverity::Blocking;
    std::string message;
    SourceRange sourceRange;
};

struct ParagraphLayoutTransactionExecutionOptions {
    FontFallbackRuntimeOptions textRuntimeOptions;
    std::function<FontFallbackRuntimeResult(const InlineItem&, const FontFallbackRuntimeOptions&)> textRuntimeProvider;
    std::function<uint64_t()> currentFontGeneration;
    PlatformProviderMetadata providerSnapshot;
    bool requireCurrentProviderSnapshot = false;
    bool useUnicodeLineBreaks = true;
    bool emergencyBreakLongRuns = true;
    bool requireCommittedShaping = false;
    GenerationObserverNotification providerRolloverReceipt;
};

struct ParagraphLayoutTransactionResult {
    ParagraphLayoutTransactionRequest request;
    ParagraphLayoutTransactionState finalState = ParagraphLayoutTransactionState::Pending;
    // Runtime arrays are frozen before layout; frames alias their shaped runs.
    std::shared_ptr<const std::vector<FontFallbackRuntimeResult>> textRuntimeResults;
    const std::vector<FontFallbackRuntimeResult>& textRuntimes() const {
        static const std::vector<FontFallbackRuntimeResult> empty;
        return textRuntimeResults ? *textRuntimeResults : empty;
    }
    ParagraphFrame paragraphFrame;
    // Stream snapshots keep line metrics and frozen runs, but can discard
    // the per-cluster projection input before the tree becomes observable.
    bool inlineFramesReleased = false;
    // Proof applies only to the immutable single text item in this request.
    bool simpleTextRun = false;
    size_t resumedLines = 0;
    bool useUnicodeLineBreaks = true;
    bool emergencyBreakLongRuns = true;
    const ParagraphFrame& frameForProjection(ParagraphFrame& scratch) const;
    bool cacheHit = false;
    bool cancelledBeforePublish = false;
    bool published = false;
    bool shapingCommitReady = false;
    bool bidiCommitReady = false;
    bool fontFallbackCommitReady = false;
    GenerationObserverNotification providerRolloverReceipt;
    TextPublicationOutcome publicationOutcome = TextPublicationOutcome::Discarded;
#if defined(DEBUG) && DEBUG
    uint64_t layoutNanoseconds = 0;
#endif
    std::vector<ParagraphLayoutTransactionIssue> issues;

    bool ready() const;
};

class ParagraphLayoutTransactionExecutor {
public:
    explicit ParagraphLayoutTransactionExecutor(std::shared_ptr<FontFallbackRuntime> textRuntime);

    // Returns an independent value snapshot; the rendering runtime shares immutable results.
    // Direct calls cache value options; opaque callbacks bypass the paragraph cache.
    ParagraphLayoutTransactionResult execute(const ParagraphLayoutTransactionRequest& request, const ParagraphLayoutTransactionExecutionOptions& options = ParagraphLayoutTransactionExecutionOptions());
    void cancel(const std::string& transactionId);
    void invalidateBeforeGeneration(size_t generation);
    // Called by a font provider when its catalog generation rolls over.
    void rolloverProviderGeneration(uint64_t generation);
    void clear();
    size_t cachedParagraphCount() const;

private:
    friend class ParagraphLayoutRuntime;
    std::shared_ptr<ParagraphLayoutTransactionResult> executeInCacheNamespace(const ParagraphLayoutTransactionRequest& request,
        const ParagraphLayoutTransactionExecutionOptions& options, uint64_t cacheNamespace,
        const ParagraphLayoutTransactionResult* previous);
    std::shared_ptr<ParagraphLayoutTransactionResult> executeWithCacheKey(const ParagraphLayoutTransactionRequest& request,
        const ParagraphLayoutTransactionExecutionOptions& options, const std::string& optionsCacheKey,
        const ParagraphLayoutTransactionResult* previous = nullptr);

    std::shared_ptr<FontFallbackRuntime> textRuntime_;
    mutable std::mutex mutex_;
    std::unordered_map<std::string, std::shared_ptr<const ParagraphLayoutTransactionResult>> cache_;
    std::deque<std::string> cacheOrder_;
    std::unordered_set<std::string> cancelledTransactions_;
    uint64_t providerGeneration_ = 0;
    size_t maxCachedParagraphs_ = 256;
};

}
