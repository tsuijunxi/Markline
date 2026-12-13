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

} // namespace md
