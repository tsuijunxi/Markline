//
//  HarfBuzzGlyphRunProduction.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "HarfBuzzShaperAdapter.h"
#include "Constants.h"

#include <string>
#include <vector>

namespace md {

enum class HarfBuzzGlyphRunIssueKind {
    MissingGlyphMapping,
    MissingClusterMapping,
    InvalidClusterRange,
    MissingSourceRange,
    ZeroAdvance,
    FallbackDiff,
    RealShaperUnavailable
};

struct HarfBuzzGlyphRunIssue {
    HarfBuzzGlyphRunIssueKind kind = HarfBuzzGlyphRunIssueKind::MissingGlyphMapping;
    IssueSeverity severity = IssueSeverity::Warning;
    std::string message;
    SourceRange sourceRange;

    static HarfBuzzGlyphRunIssue create(HarfBuzzGlyphRunIssueKind kind, IssueSeverity severity, const std::string& message,
                                        SourceRange sourceRange = SourceRange());
};

struct HarfBuzzGlyphRunProductionContract {
    HarfBuzzAdapterResult adapterResult;
    ShapedTextRun fallbackRun;
    bool hasFallbackRun = false;
    std::vector<HarfBuzzGlyphRunIssue> issues;
    double advanceDelta = 0.0;
    size_t glyphCountDelta = 0;

    bool readyForProduction() const;
    bool usedRealShaper() const;
    size_t blockingIssueCount() const;
    size_t warningIssueCount() const;
    static HarfBuzzGlyphRunProductionContract build(const HarfBuzzAdapterResult& adapterResult, const ShapedTextRun& fallbackRun = ShapedTextRun(),
        bool hasFallbackRun = false);
};

enum class HarfBuzzShapingTransactionState {
    Pending,
    Prepared,
    Committed,
    Aborted
};

struct HarfBuzzShapingTransactionResult {
    HarfBuzzGlyphRunProductionContract contract;
    HarfBuzzShapingTransactionState state = HarfBuzzShapingTransactionState::Pending;
    bool published = false;

    bool readyToPublish() const;
    // Golden-corpus comparison is opt-in; production mapping validation always runs.
    static HarfBuzzShapingTransactionResult execute(const std::string& text, const TextShaperOptions& shaperOptions, const HarfBuzzFontRequest& fontRequest,
        const HarfBuzzFontProvider& fontProvider,
        const HarfBuzzAdapterOptions& adapterOptions = HarfBuzzAdapterOptions(), bool collectFallbackDiff = false);
};

}
