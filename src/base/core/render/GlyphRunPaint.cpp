//
//  GlyphRunPaint.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

//
//  GlyphRunPaint.cpp
//  Markline
//

#include "GlyphRunPaint.h"

#include <algorithm>
#include <sstream>

namespace md {

bool GlyphRunPaintContract::empty() const {
    return glyphs.empty();
}

bool GlyphRunPaintContract::requiresPlatformTextFallback() const {
    return !empty() && !hasResolvedGlyphIds;
}

bool GlyphRunPaintRequest::valid() const {
    return run && !stableFontId.empty() && fontGeneration > 0 && !run->empty() && run->hasResolvedGlyphIds;
}

static size_t clusterIndexForGlyph(const ShapedTextRun& run, size_t glyphIndex) {
    for (size_t i = 0; i < run.clusters.size(); ++i) {
        const TextCluster& cluster = run.clusters[i];
        if (glyphIndex >= cluster.glyphStart && glyphIndex < cluster.glyphEnd) {
            return i;
        }
    }
    return 0;
}

static SourceRange sourceRangeForGlyph(const ShapedTextRun& run, size_t glyphIndex) {
    if (glyphIndex < run.glyphs.size() && run.glyphs[glyphIndex].sourceRange.isValid()) {
        return run.glyphs[glyphIndex].sourceRange;
    }
    size_t clusterIndex = clusterIndexForGlyph(run, glyphIndex);
    if (clusterIndex < run.clusters.size()) {
        return run.clusters[clusterIndex].sourceRange;
    }
    return SourceRange();
}

GlyphRunPaintContract GlyphRunPaintContract::build(const ShapedTextRun& run, const TextShaperOptions& options, double originX, double baselineY) {
    GlyphRunPaintContract contract;
    contract.text = run.text;
    contract.fontName = options.fontName;
    contract.fontStyle = options.fontStyle;
    contract.fontSize = options.fontSize;
    contract.direction = run.direction;
    contract.originX = originX;
    contract.baselineY = baselineY;
    contract.advanceX = run.advanceX;
    contract.advanceY = run.advanceY;
    contract.clusters = run.clusterMappings();

    double cursorX = originX;
    double cursorY = baselineY;
    bool hasGlyph = false;
    bool allGlyphIdsResolved = !run.glyphs.empty();
    for (size_t i = 0; i < run.glyphs.size(); ++i) {
        const GlyphPosition& glyph = run.glyphs[i];
        GlyphPaintSpan span;
        span.glyphIndex = i;
        span.clusterIndex = clusterIndexForGlyph(run, i);
        span.glyphId = glyph.glyphId;
        span.x = cursorX + glyph.xOffset;
        span.y = cursorY + glyph.yOffset;
        span.xAdvance = glyph.xAdvance;
        span.yAdvance = glyph.yAdvance;
        span.sourceRange = sourceRangeForGlyph(run, i);
        contract.glyphs.push_back(span);

        if (span.sourceRange.isValid()) {
            if (!contract.sourceRange.isValid()) {
                contract.sourceRange = span.sourceRange;
            } else {
                contract.sourceRange.start = std::min(contract.sourceRange.start, span.sourceRange.start);
                contract.sourceRange.end = std::max(contract.sourceRange.end, span.sourceRange.end);
            }
        }
        if (glyph.glyphId == 0 && !glyph.notdefFallback) {
            allGlyphIdsResolved = false;
        }
        hasGlyph = true;
        cursorX += glyph.xAdvance;
        cursorY += glyph.yAdvance;
    }

    contract.hasResolvedGlyphIds = hasGlyph && allGlyphIdsResolved;
    return contract;
}

}
