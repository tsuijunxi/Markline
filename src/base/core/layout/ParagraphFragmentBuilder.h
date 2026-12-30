//
//  ParagraphFragmentBuilder.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "GenerationObserverRegistry.h"
#include "LayoutEnvironment.h"
#include "ParagraphLayoutTransaction.h"
#include "RenderTypes.h"
#include "TextPublicationOutcome.h"

#include <cstddef>
#include <string>
#include <vector>

namespace md {

enum class ParagraphFragmentIssueKind {
    TransactionNotReady,
    MissingRetainedGlyphRun,
    MissingFontIdentity,
    UnresolvedGlyphId,
    SourceRangeMismatch
};

struct ParagraphFragmentIssue {
    ParagraphFragmentIssueKind kind = ParagraphFragmentIssueKind::TransactionNotReady;
    std::string machineReason;
    SourceRange sourceRange;
};

constexpr uint32_t kParagraphFragmentSchemaVersion = 1;

// Local paint data is independent of the publication's node IDs. Freeze
// complete pages only. A new projection borrows no previous document, and
// a partial page is copied without retaining its superseded suffix.
class ParagraphFragments {
    static constexpr size_t capacity = 32;
    using Buffer = std::vector<FrameRenderItem>;
    struct Page {
        Buffer items;
        size_t text = 0;
        size_t runs = 0;
        size_t glyphs = 0;
        bool other = false;
    };
    std::vector<std::shared_ptr<const Page>> pages_;
    Buffer tail_;
    size_t prefix() const { return pages_.size() * capacity; }

public:
    size_t size() const { return prefix() + tail_.size(); }
    bool empty() const { return size() == 0; }
    const FrameRenderItem& operator[](size_t i) const {
        return i < prefix() ? pages_[i / capacity]->items[i % capacity] : tail_[i - prefix()];
    }
    const FrameRenderItem& front() const { return (*this)[0]; }
    struct Iterator {
        const ParagraphFragments* owner;
        size_t offset;
        const FrameRenderItem& operator*() const { return (*owner)[offset]; }
        Iterator& operator++() { ++offset; return *this; }
        bool operator!=(Iterator rhs) const { return owner != rhs.owner || offset != rhs.offset; }
    };
    Iterator begin() const { return {this, 0}; }
    Iterator end() const { return {this, size()}; }
    void reserve(size_t n) { tail_.reserve(n - prefix()); }
    void push_back(FrameRenderItem&& item) { tail_.push_back(std::move(item)); }
    void push_back(const FrameRenderItem& item) { tail_.push_back(item); }
    Buffer& draft() { return tail_; }
    FrameRenderItem& edit(size_t index) { return tail_[index - prefix()]; }
    void seal();
    size_t share(const ParagraphFragments& from, size_t lines, size_t& runs, size_t& glyphs);
    bool validCounts(size_t runs, size_t glyphs) const;
};

struct ParagraphFragmentProjection {
    uint32_t schemaVersion = kParagraphFragmentSchemaVersion;
    uint64_t fontGeneration = 0;
    uint64_t documentGeneration = 0;
    GenerationObserverNotification providerRolloverReceipt;
    TextPublicationOutcome publicationOutcome = TextPublicationOutcome::Discarded;
    FramePublicationReceipt publicationReceipt;
    ParagraphFragments fragments;
    std::vector<ParagraphFragmentIssue> issues;
    size_t retainedRunCount = 0;
    size_t reusedLines = 0;
    size_t glyphCount = 0;
    size_t shapingInvocationCount = 0;
    bool sourceMapReady = false;
    bool immutableGlyphPayloadReady = false;

    bool ready() const;
};

class ParagraphFragmentBuilder final {
public:
    static ParagraphFragmentProjection build(const ParagraphLayoutTransactionResult& transaction);
    // Fragment geometry stays paragraph-local; glyph paint coordinates include the supplied offset.
    // Enable coalescing only when no later stage will resolve per-frame text styles.
    static ParagraphFragmentProjection build(const ParagraphLayoutTransactionResult& transaction, const LayoutEnvironment& environment, double paintOffsetX = 0.0, double paintOffsetY = 0.0, bool coalesceText = false);
    static const char* issueKindName(ParagraphFragmentIssueKind kind);
private:
    friend class ParagraphRenderNode;
    static ParagraphFragmentProjection buildWithPrefix(const ParagraphLayoutTransactionResult& transaction,
        const LayoutEnvironment& environment, double paintOffsetX, double paintOffsetY, bool coalesceText,
        const ParagraphFragmentProjection* previous);
};

} // namespace md
