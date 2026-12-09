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

struct ParagraphFragmentProjection {
    uint32_t schemaVersion = kParagraphFragmentSchemaVersion;
    uint64_t fontGeneration = 0;
    uint64_t documentGeneration = 0;
    GenerationObserverNotification providerRolloverReceipt;
    TextPublicationOutcome publicationOutcome = TextPublicationOutcome::Discarded;
    FramePublicationReceipt publicationReceipt;
    std::vector<FrameRenderItem> fragments;
    std::vector<ParagraphFragmentIssue> issues;
    size_t retainedRunCount = 0;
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
};

} // namespace md
