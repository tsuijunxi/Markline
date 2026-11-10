//
//  AndroidProductionTextRenderReport.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "TextPublicationOutcome.h"

#include <cstddef>
#include <string>

namespace md {

enum class AndroidProductionTextRenderDecision {
    CommittedRenderPlan,
    RetryCurrentGeneration,
    FallbackRenderer
};

struct AndroidProductionTextRenderReport {
    AndroidProductionTextRenderDecision decision = AndroidProductionTextRenderDecision::FallbackRenderer;
    TextPublicationOutcome publicationOutcome = TextPublicationOutcome::Discarded;
    size_t totalCommands = 0;
    size_t retainedTextCommands = 0;
    size_t directGlyphCommands = 0;
    size_t glyphPathCommands = 0;
    size_t skippedNonTextCommands = 0;
    size_t failedCommands = 0;
    size_t nativePaintRejections = 0;
    size_t providerReceiptMismatches = 0;
    size_t glyphCount = 0;
    size_t glyphPayloadBytes = 0;
    size_t outlineEntriesRequired = 0;
    bool publishable = false;
    bool transactionDiscarded = false;
    bool usedPlainTextFallback = false;
    std::string machineReason;

    bool ready() const;
};

const char* androidProductionTextRenderDecisionName(AndroidProductionTextRenderDecision decision);

} // namespace md
