//
//  GraphicsPaint.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "PublicationReceipt.h"

#include <cstddef>
#include <string>

namespace md {

enum class PaintMode {
    Draw,
    Validate
};

enum class GlyphPaintStatus {
    Painted,
    Retry,
    Fallback
};

struct GlyphPaintResult {
    GlyphPaintStatus status = GlyphPaintStatus::Fallback;
    bool providerReceiptMismatch = false;
    bool usedGlyphPath = false;
    bool glyphPathRequired = false;
    bool glyphPathFailed = false;
    bool retainedGlyphFailure = false;
};

struct RenderPlanPaintResult {
    PaintMode mode = PaintMode::Draw;
    size_t totalCommands = 0;
    size_t directTextCommands = 0;
    size_t directGlyphCommands = 0;
    size_t directGlyphPathCommands = 0;
    size_t plainTextFallbackCommands = 0;
    size_t glyphPathRequiredCommands = 0;
    size_t glyphPathFailures = 0;
    size_t retainedGlyphFailures = 0;
    size_t providerReceiptMismatches = 0;
    size_t skippedCommands = 0;
    size_t culledCommands = 0;
    size_t directRuleCommands = 0;
    size_t directContainerCommands = 0;
    size_t directTableCellCommands = 0;
    size_t directCustomViewCommands = 0;
    size_t tablePaintFailures = 0;
    bool usedFallback = false;
    bool publishable = true;
    TextPublicationOutcome publicationOutcome = TextPublicationOutcome::Committed;
    bool stableLineReady = false;
    std::string stableLineFailureReason;

    size_t paintedCommands() const {
        return directTextCommands + directGlyphCommands + directGlyphPathCommands + plainTextFallbackCommands + directRuleCommands + directContainerCommands +
            directTableCellCommands + directCustomViewCommands;
    }
};

} // namespace md
