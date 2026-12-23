//
//  AndroidRetainedGlyphBackend.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidRetainedGlyphBackend.h"

namespace md {

AndroidRetainedGlyphPaintResult AndroidRetainedGlyphBackend::failure(AndroidRetainedGlyphPaintStatus status, AndroidRetainedGlyphFallbackAction fallback) {
    AndroidRetainedGlyphPaintResult result;
    result.status = status;
    result.fallbackAction = fallback;
    return result;
}

bool AndroidRetainedGlyphPaintResult::drawn() const {
    return status == AndroidRetainedGlyphPaintStatus::Drawn && fallbackAction == AndroidRetainedGlyphFallbackAction::None;
}

AndroidRetainedGlyphPaintResult AndroidRetainedGlyphBackend::paint(const GlyphRunPaintRequest& paintRequest, const AndroidGlyphDrawSink& sink,
    const AndroidRetainedGlyphPaintOptions& options) {
    if (!paintRequest.valid()) {
        return failure(AndroidRetainedGlyphPaintStatus::MissingPayload, AndroidRetainedGlyphFallbackAction::LegacyRenderer);
    }
    if (options.currentFontGeneration != 0 && paintRequest.fontGeneration != options.currentFontGeneration) {
        return failure(AndroidRetainedGlyphPaintStatus::StaleFontGeneration, AndroidRetainedGlyphFallbackAction::LegacyRenderer);
    }
    if (options.currentProviderRolloverSequence != 0 && (paintRequest.providerRolloverSequence != options.currentProviderRolloverSequence ||
         paintRequest.providerRolloverGeneration != options.currentProviderRolloverGeneration)) {
        return failure(AndroidRetainedGlyphPaintStatus::StaleFontGeneration, AndroidRetainedGlyphFallbackAction::LegacyRenderer);
    }
    if (paintRequest.containsColorGlyphs && !options.supportsColorGlyphs) {
        return failure(AndroidRetainedGlyphPaintStatus::ColorGlyphUnsupported, AndroidRetainedGlyphFallbackAction::LegacyRenderer);
    }
    if (options.apiLevel < 31) {
        return failure(AndroidRetainedGlyphPaintStatus::ApiUnavailable, AndroidRetainedGlyphFallbackAction::GlyphPathRequired);
    }
    if (!sink) {
        return failure(AndroidRetainedGlyphPaintStatus::CanvasUnavailable, AndroidRetainedGlyphFallbackAction::LegacyRenderer);
    }

    AndroidGlyphDrawRequest drawRequest;
    drawRequest.stableFontId = paintRequest.stableFontId;
    drawRequest.fontGeneration = paintRequest.fontGeneration;
    drawRequest.containsColorGlyphs = paintRequest.containsColorGlyphs;
    const GlyphRunPaintContract& contract = *paintRequest.run;
    drawRequest.fontSize = contract.textPaint.fontSize;
    drawRequest.fontStyle = contract.textPaint.fontStyle;
    const size_t glyphEnd = std::min(paintRequest.glyphEnd, contract.glyphs.size());
    const size_t glyphCount = glyphEnd - std::min(paintRequest.glyphBegin, glyphEnd);
    drawRequest.glyphIds.reserve(glyphCount);
    drawRequest.positions.reserve(glyphCount * 2);
    for (size_t index = std::min(paintRequest.glyphBegin, glyphEnd); index < glyphEnd; ++index) {
        const GlyphPaintSpan& glyph = contract.glyphs[index];
        drawRequest.glyphIds.push_back(glyph.glyphId);
        drawRequest.positions.push_back(static_cast<float>(paintRequest.originX + glyph.x));
        drawRequest.positions.push_back(static_cast<float>(paintRequest.originY + glyph.y));
    }
    if (drawRequest.glyphIds.empty() || drawRequest.positions.size() != drawRequest.glyphIds.size() * 2) {
        return failure(AndroidRetainedGlyphPaintStatus::InvalidGlyphPositions, AndroidRetainedGlyphFallbackAction::LegacyRenderer);
    }

    AndroidRetainedGlyphPaintResult result;
    result.glyphCount = drawRequest.glyphIds.size();
    result.invokedGlyphSink = true;
    const AndroidGlyphSinkStatus sinkStatus = sink(drawRequest);
    switch (sinkStatus) {
        case AndroidGlyphSinkStatus::Drawn: result.status = AndroidRetainedGlyphPaintStatus::Drawn; break;
        case AndroidGlyphSinkStatus::FontUnavailable: result.status = AndroidRetainedGlyphPaintStatus::FontUnavailable; break;
        case AndroidGlyphSinkStatus::CanvasUnavailable: result.status = AndroidRetainedGlyphPaintStatus::CanvasUnavailable; break;
        case AndroidGlyphSinkStatus::InvocationFailed: result.status = AndroidRetainedGlyphPaintStatus::InvocationFailed; break;
    }
    result.fallbackAction = result.status == AndroidRetainedGlyphPaintStatus::Drawn ?
        AndroidRetainedGlyphFallbackAction::None : AndroidRetainedGlyphFallbackAction::LegacyRenderer;
    return result;
}

}
