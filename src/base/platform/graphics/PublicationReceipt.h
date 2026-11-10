//
//  PublicationReceipt.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

// Shared publication contract for layout producers and platform painters.

#include <cstdint>
#include <vector>

namespace md {

enum class TextPublicationOutcome {
    Committed,
    Retry,
    Discarded,
    Fallback
};

struct FramePublicationReceipt {
    uint64_t documentGeneration = 0;
    uint64_t providerRolloverGeneration = 0;
    uint64_t providerRolloverSequence = 0;
    TextPublicationOutcome outcome = TextPublicationOutcome::Committed;

    bool hasProvenance() const {
        return documentGeneration != 0 || providerRolloverGeneration != 0 || providerRolloverSequence != 0;
    }
};

inline bool framePublicationReceiptsEqual(const FramePublicationReceipt& left, const FramePublicationReceipt& right) {
    return left.documentGeneration == right.documentGeneration && left.providerRolloverGeneration == right.providerRolloverGeneration &&
           left.providerRolloverSequence == right.providerRolloverSequence && left.outcome == right.outcome;
}

inline const char* textPublicationOutcomeName(TextPublicationOutcome outcome) {
    switch (outcome) {
        case TextPublicationOutcome::Committed: return "committed";
        case TextPublicationOutcome::Retry: return "retry";
        case TextPublicationOutcome::Discarded: return "discarded";
        case TextPublicationOutcome::Fallback: return "fallback";
    }
    return "discarded";
}

inline bool textPublicationOutcomeIsCommitted(TextPublicationOutcome outcome) {
    return outcome == TextPublicationOutcome::Committed;
}

inline TextPublicationOutcome aggregateTextPublicationOutcomes(const std::vector<TextPublicationOutcome>& outcomes) {
    bool sawDiscarded = false;
    bool sawFallback = false;
    for (const TextPublicationOutcome outcome : outcomes) {
        if (outcome == TextPublicationOutcome::Retry) return TextPublicationOutcome::Retry;
        if (outcome == TextPublicationOutcome::Discarded) sawDiscarded = true;
        if (outcome == TextPublicationOutcome::Fallback) sawFallback = true;
    }
    if (sawDiscarded) return TextPublicationOutcome::Discarded;
    if (sawFallback) return TextPublicationOutcome::Fallback;
    return outcomes.empty() ? TextPublicationOutcome::Discarded : TextPublicationOutcome::Committed;
}

inline bool textPublicationOutcomesReady(const std::vector<TextPublicationOutcome>& outcomes) {
    return !outcomes.empty() && aggregateTextPublicationOutcomes(outcomes) == TextPublicationOutcome::Committed;
}

}
