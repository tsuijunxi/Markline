//
//  AndroidRetainedGlyphBackend.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "GlyphRunPaint.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace md {

enum class AndroidGlyphSinkStatus {
    Drawn,
    FontUnavailable,
    CanvasUnavailable,
    InvocationFailed
};

enum class AndroidRetainedGlyphPaintStatus {
    Drawn,
    MissingPayload,
    ApiUnavailable,
    StaleFontGeneration,
    ColorGlyphUnsupported,
    InvalidGlyphPositions,
    FontUnavailable,
    CanvasUnavailable,
    InvocationFailed
};

enum class AndroidRetainedGlyphFallbackAction {
    None,
    GlyphPathRequired,
    LegacyRenderer
};

struct AndroidGlyphDrawRequest {
    std::string stableFontId;
    uint64_t fontGeneration = 0;
    int fontSize = 0;
    int fontStyle = 0;
    std::vector<uint32_t> glyphIds;
    std::vector<float> positions;
    bool containsColorGlyphs = false;
};

using AndroidGlyphDrawSink = std::function<AndroidGlyphSinkStatus(const AndroidGlyphDrawRequest&)>;

struct AndroidRetainedGlyphPaintOptions {
    int apiLevel = 0;
    uint64_t currentFontGeneration = 0;
    uint64_t currentProviderRolloverGeneration = 0;
    uint64_t currentProviderRolloverSequence = 0;
    bool supportsColorGlyphs = true;
};

struct AndroidRetainedGlyphPaintResult {
    AndroidRetainedGlyphPaintStatus status = AndroidRetainedGlyphPaintStatus::MissingPayload;
    AndroidRetainedGlyphFallbackAction fallbackAction = AndroidRetainedGlyphFallbackAction::LegacyRenderer;
    size_t glyphCount = 0;
    bool invokedGlyphSink = false;

    bool drawn() const;
};

class AndroidRetainedGlyphBackend final {
public:
    static AndroidRetainedGlyphPaintResult paint(const GlyphRunPaintRequest& request, const AndroidGlyphDrawSink& sink,
        const AndroidRetainedGlyphPaintOptions& options);

private:
    static AndroidRetainedGlyphPaintResult failure(AndroidRetainedGlyphPaintStatus status, AndroidRetainedGlyphFallbackAction fallback);
};

}
