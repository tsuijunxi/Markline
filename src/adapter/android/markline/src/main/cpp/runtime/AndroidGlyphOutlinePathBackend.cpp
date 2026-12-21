//
//  AndroidGlyphOutlinePathBackend.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidGlyphOutlinePathBackend.h"
#include "AndroidFontStyleSynthesis.h"

namespace md {

AndroidGlyphPathPaintResult AndroidGlyphPathBackend::failure(AndroidGlyphPathPaintStatus status) {
    AndroidGlyphPathPaintResult result;
    result.status = status;
    return result;
}

namespace {

GlyphOutlineCommand transform(const GlyphOutlineCommand& command, double scale, double x, double y) {
    GlyphOutlineCommand result = command;
    result.x1 = x + command.x1 * scale;
    result.y1 = y - command.y1 * scale;
    result.x2 = x + command.x2 * scale;
    result.y2 = y - command.y2 * scale;
    result.x3 = x + command.x3 * scale;
    result.y3 = y - command.y3 * scale;
    return result;
}

}

bool AndroidGlyphOutline::ready() const {
    return status == AndroidGlyphOutlineStatus::Ready && unitsPerEm > 0;
}

AndroidGlyphOutlineCache::AndroidGlyphOutlineCache(size_t capacity) : entries((capacity == 0 ? 1 : capacity) * 256 * 1024, capacity == 0 ? 1 : capacity) {}

std::string AndroidGlyphOutlineCache::key(const std::string& stableFontId, uint64_t generation, uint32_t glyphId) const {
    std::string result;
    result.reserve(stableFontId.size() + 56);
    result.append(std::to_string(stableFontId.size())).append(":").append(stableFontId);
    result.append(":").append(std::to_string(generation)).append(":").append(std::to_string(glyphId));
    return result;
}

AndroidGlyphOutline AndroidGlyphOutlineCache::resolve(const std::string& stableFontId, uint64_t generation, uint32_t glyphId,
                                                      const AndroidGlyphOutlineProvider& provider, bool* cacheHit) {
    const std::string cacheKey = key(stableFontId, generation, glyphId);
    const std::shared_ptr<const AndroidGlyphOutline> found = entries.get(cacheKey, generation);
    if (found) { if (cacheHit) *cacheHit = true; return *found; }
    if (cacheHit) *cacheHit = false;
    if (!provider) return {};
    AndroidGlyphOutline outline = provider(stableFontId, generation, glyphId);
    if (!outline.ready()) return outline;

    const size_t cost = sizeof(AndroidGlyphOutline) + outline.commands.size() * sizeof(GlyphOutlineCommand);
    entries.put(cacheKey, generation, cost, std::make_shared<const AndroidGlyphOutline>(outline));
    return outline;
}

void AndroidGlyphOutlineCache::invalidateBeforeGeneration(uint64_t generation) {
    entries.invalidateBeforeGeneration(generation);
}

size_t AndroidGlyphOutlineCache::size() const {
    return entries.size();
}

bool AndroidGlyphPathPaintResult::drawn() const {
    return status == AndroidGlyphPathPaintStatus::Drawn && !usedLegacyText;
}

AndroidGlyphPathPaintResult AndroidGlyphPathBackend::paint(const GlyphRunPaintRequest& paintRequest, AndroidGlyphOutlineCache& cache,
    const AndroidGlyphOutlineProvider& provider, const AndroidGlyphPathSink& sink,
    const AndroidGlyphPathPaintOptions& options) {
    if (!paintRequest.valid()) return failure(AndroidGlyphPathPaintStatus::MissingPayload);
    if (options.currentFontGeneration != 0 && paintRequest.fontGeneration != options.currentFontGeneration) {
        return failure(AndroidGlyphPathPaintStatus::StaleFontGeneration);
    }
    if (paintRequest.containsColorGlyphs && !options.supportsColorGlyphPaths) {
        return failure(AndroidGlyphPathPaintStatus::ColorGlyphRequiresNativeBackend);
    }
    if (!provider) return failure(AndroidGlyphPathPaintStatus::ProviderUnavailable);
    if (!sink) return failure(AndroidGlyphPathPaintStatus::CanvasUnavailable);

    AndroidGlyphPathPaintResult result;
    const GlyphRunPaintContract& contract = *paintRequest.run;
    const size_t glyphEnd = std::min(paintRequest.glyphEnd, contract.glyphs.size());
    for (size_t index = std::min(paintRequest.glyphBegin, glyphEnd); index < glyphEnd; ++index) {
        const GlyphPaintSpan& glyph = contract.glyphs[index];
#if defined(DEBUG) && DEBUG
        bool cacheHit = false;
        bool* cacheHitResult = &cacheHit;
#else
        bool* cacheHitResult = nullptr;
#endif
        AndroidGlyphOutline outline = cache.resolve(paintRequest.stableFontId, paintRequest.fontGeneration, glyph.glyphId, provider, cacheHitResult);
        if (!outline.ready()) {
            switch (outline.status) {
                case AndroidGlyphOutlineStatus::FontUnavailable:
                    return failure(AndroidGlyphPathPaintStatus::ProviderUnavailable);
                case AndroidGlyphOutlineStatus::MissingGlyph:
                    return failure(AndroidGlyphPathPaintStatus::MissingGlyph);
                case AndroidGlyphOutlineStatus::UnsupportedOutlineFormat:
                    return failure(AndroidGlyphPathPaintStatus::UnsupportedOutlineFormat);
                case AndroidGlyphOutlineStatus::InvalidOutline:
                case AndroidGlyphOutlineStatus::Ready:
                    return failure(AndroidGlyphPathPaintStatus::InvalidOutline);
            }
        }
        AndroidGlyphPathDrawRequest drawRequest;
        drawRequest.stableFontId = paintRequest.stableFontId;
        drawRequest.fontGeneration = paintRequest.fontGeneration;
        drawRequest.glyphId = glyph.glyphId;
        drawRequest.boldStrokeWidth = androidSyntheticBoldStrokeWidth(contract.textPaint.fontSize, contract.textPaint.fontStyle, outline.fontWeight, paintRequest.containsColorGlyphs);
        const double scale = static_cast<double>(contract.textPaint.fontSize) / outline.unitsPerEm;
        const double x = paintRequest.originX + glyph.x;
        const double y = paintRequest.originY + glyph.y;
        drawRequest.commands.reserve(outline.commands.size());
        for (const GlyphOutlineCommand& command : outline.commands) {
            drawRequest.commands.push_back(transform(command, scale, x, y));
        }
        const AndroidGlyphPathSinkStatus sinkStatus = sink(drawRequest);
        if (sinkStatus == AndroidGlyphPathSinkStatus::CanvasUnavailable) {
            return failure(AndroidGlyphPathPaintStatus::CanvasUnavailable);
        }
        if (sinkStatus == AndroidGlyphPathSinkStatus::InvocationFailed) {
            return failure(AndroidGlyphPathPaintStatus::InvocationFailed);
        }
#if defined(DEBUG) && DEBUG
        ++result.glyphCount;
        if (cacheHit) ++result.cacheHits;
#endif
    }
    result.status = AndroidGlyphPathPaintStatus::Drawn;
    return result;
}

}
