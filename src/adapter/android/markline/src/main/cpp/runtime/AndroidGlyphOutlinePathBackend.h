//
//  AndroidGlyphOutlinePathBackend.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "GlyphRunPaint.h"
#include "GenerationCostLruCache.h"
#include "FontTypes.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace md {

enum class AndroidGlyphOutlineStatus {
    Ready,
    FontUnavailable,
    MissingGlyph,
    UnsupportedOutlineFormat,
    InvalidOutline
};

struct AndroidGlyphOutline {
    AndroidGlyphOutlineStatus status = AndroidGlyphOutlineStatus::MissingGlyph;
    uint32_t glyphId = 0;
    int unitsPerEm = 0;
    int fontWeight = 400;
    std::vector<GlyphOutlineCommand> commands;

    bool ready() const;
};

using AndroidGlyphOutlineProvider = std::function<AndroidGlyphOutline(const std::string& stableFontId, uint64_t fontGeneration, uint32_t glyphId)>;

class AndroidGlyphOutlineCache {
public:
    explicit AndroidGlyphOutlineCache(size_t capacity = 512);

    AndroidGlyphOutline resolve(const std::string& stableFontId, uint64_t fontGeneration, uint32_t glyphId, const AndroidGlyphOutlineProvider& provider,
                                bool* cacheHit = nullptr);
    void invalidateBeforeGeneration(uint64_t generation);
    size_t size() const;

private:
    std::string key(const std::string& stableFontId, uint64_t generation, uint32_t glyphId) const;
    GenerationCostLruCache<AndroidGlyphOutline> entries;
};

struct AndroidGlyphPathDrawRequest {
    std::string stableFontId;
    uint64_t fontGeneration = 0;
    uint32_t glyphId = 0;
    float boldStrokeWidth = 0;
    std::vector<GlyphOutlineCommand> commands;
};

enum class AndroidGlyphPathSinkStatus { Drawn, CanvasUnavailable, InvocationFailed };
using AndroidGlyphPathSink = std::function<AndroidGlyphPathSinkStatus(const AndroidGlyphPathDrawRequest&)>;

enum class AndroidGlyphPathPaintStatus {
    Drawn,
    MissingPayload,
    StaleFontGeneration,
    ColorGlyphRequiresNativeBackend,
    ProviderUnavailable,
    MissingGlyph,
    UnsupportedOutlineFormat,
    InvalidOutline,
    CanvasUnavailable,
    InvocationFailed
};

struct AndroidGlyphPathPaintOptions {
    uint64_t currentFontGeneration = 0;
    bool supportsColorGlyphPaths = false;
};

struct AndroidGlyphPathPaintResult {
    AndroidGlyphPathPaintStatus status = AndroidGlyphPathPaintStatus::MissingPayload;
    // Diagnostic counts remain zero in Release; drawing status is always available.
    size_t glyphCount = 0;
    size_t cacheHits = 0;
    bool usedLegacyText = false;

    bool drawn() const;
};

class AndroidGlyphPathBackend final {
public:
    static AndroidGlyphPathPaintResult paint(const GlyphRunPaintRequest& request, AndroidGlyphOutlineCache& cache, const AndroidGlyphOutlineProvider& provider,
        const AndroidGlyphPathSink& sink, const AndroidGlyphPathPaintOptions& options = AndroidGlyphPathPaintOptions());

private:
    static AndroidGlyphPathPaintResult failure(AndroidGlyphPathPaintStatus status);
};

}
