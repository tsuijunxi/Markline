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
#include "ParagraphLayout.h"

#include <algorithm>
#include <utility>

namespace md {

bool GlyphRunPaintContract::empty() const {
    return glyphs.empty();
}

bool GlyphRunPaintContract::requiresPlatformTextFallback() const {
    return !empty() && !hasResolvedGlyphIds;
}

void GlyphRunPaintContract::append(const GlyphRunPaintContract& next) {
    if (next.glyphs.empty() || next.clusters.empty()) return;
    // Check the complete merge before modifying either retained buffer.
    checkedClusterIndexAdd(checkedClusterIndex(glyphs.size()), next.glyphs.size());
    checkedClusterIndexAdd(checkedClusterIndex(textPaint.text.size()), next.textPaint.text.size());
    for (const auto& cluster : next.clusters) {
        checkedClusterIndexAdd(cluster.glyphStart, glyphs.size());
        checkedClusterIndexAdd(cluster.glyphEnd, glyphs.size());
        checkedClusterIndexAdd(cluster.utf8Start, textPaint.text.size());
        checkedClusterIndexAdd(cluster.utf8End, textPaint.text.size());
    }
    if (glyphs.empty() || clusters.empty()) { *this = next; return; }
    const size_t glyphOffset = glyphs.size();
    const size_t clusterOffset = clusters.size();
    const size_t byteOffset = textPaint.text.size();
    glyphs.insert(glyphs.end(), next.glyphs.begin(), next.glyphs.end());
    clusters.insert(clusters.end(), next.clusters.begin(), next.clusters.end());
    for (size_t index = clusterOffset; index < clusters.size(); ++index) {
        auto& cluster = clusters[index];
        cluster.glyphStart += static_cast<uint32_t>(glyphOffset);
        cluster.glyphEnd += static_cast<uint32_t>(glyphOffset);
        cluster.utf8Start += static_cast<uint32_t>(byteOffset);
        cluster.utf8End += static_cast<uint32_t>(byteOffset);
    }
    textPaint.text += next.textPaint.text;
    advanceX += next.advanceX;
    advanceY += next.advanceY;
    sourceRange.end = next.sourceRange.end;
    hasResolvedGlyphIds = hasResolvedGlyphIds && next.hasResolvedGlyphIds;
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
    contract.reset(run, options, originX, baselineY);
    return contract;
}

void GlyphRunPaintContract::reset(const InlineFrameItem& item, const TextShaperOptions& options, double x, double baseline) {
    if (!item.isClusterSlice()) {
        static const ShapedTextRun empty;
        reset(item.shapedText ? *item.shapedText : empty, options, x, baseline);
        // Whole-run callers already supply absolute source ranges. Dense entity
        // binding belongs to cluster slices; preserve whole-run validation.
        if (item.shapedSourceOffset != 0 && !item.remapGlyphSourceRanges()) {
            for (auto& glyph : glyphs) glyph.sourceRange = item.bindSource(glyph.sourceRange);
            for (auto& cluster : clusters) cluster.sourceRange = item.bindSource(cluster.sourceRange);
            sourceRange = item.bindSource(sourceRange);
        }
        return;
    }
    const auto slice = item.text();
    checkedClusterIndex(slice.size());
    textPaint.text.assign(slice.data(), slice.size()); textPaint.fontName = options.fontName; textPaint.fontStyle = options.fontStyle; textPaint.fontSize = options.fontSize;
    originX = x; baselineY = baseline; advanceX = item.width; advanceY = 0;
    glyphs.clear(); clusters.clear(); sourceRange = {}; hasResolvedGlyphIds = false;
    if (!item.shapedText || item.shapedClusterIndex >= item.shapedText->clusters.size()) return;
    const auto& run = *item.shapedText;
    const auto range = item.glyphRange();
    const size_t start = range.first, end = range.second;
    direction = run.direction;
    checkedClusterIndex(end - start);
    glyphs.reserve(end - start);
    clusters.push_back({0, slice.size(), 0, end - start, item.sourceRange});
    double cursorX = x, cursorY = baseline;
    bool resolved = end > start;
    for (size_t index = start; index < end; ++index) {
        const auto& glyph = run.glyphs[index];
        GlyphPaintSpan span;
        span.glyphId = glyph.glyphId;
        span.x = cursorX + glyph.xOffset; span.y = cursorY + glyph.yOffset;
        span.xAdvance = glyph.xAdvance;
        span.sourceRange = !glyph.sourceRange.isValid() ? item.sourceRange : item.bindSource(glyph.sourceRange);
        glyphs.push_back(span);
        if (span.sourceRange.isValid()) {
            if (!sourceRange.isValid()) sourceRange = span.sourceRange;
            else { sourceRange.start = std::min(sourceRange.start, span.sourceRange.start); sourceRange.end = std::max(sourceRange.end, span.sourceRange.end); }
        }
        if (!glyph.glyphId && !glyph.notdefFallback) resolved = false;
        cursorX += glyph.xAdvance; cursorY += glyph.yAdvance;
    }
    hasResolvedGlyphIds = resolved;
}

void GlyphRunPaintContract::reset(const ShapedTextRun& run, const TextShaperOptions& options, double originX, double baselineY) {
    checkedClusterIndex(run.text.size());
    checkedClusterIndex(run.glyphs.size());
    auto& contract = *this;
    contract.textPaint.text = run.text;
    contract.textPaint.fontName = options.fontName;
    contract.textPaint.fontStyle = options.fontStyle;
    contract.textPaint.fontSize = options.fontSize;
    contract.direction = run.direction;
    contract.originX = originX;
    contract.baselineY = baselineY;
    contract.advanceX = run.advanceX;
    contract.advanceY = run.advanceY;
    contract.sourceRange = {};
    contract.glyphs.clear();
    contract.glyphs.reserve(run.glyphs.size());
    contract.clusters.clear();
    contract.clusters.reserve(run.clusters.size());
    for (const auto& cluster : run.clusters) {
        contract.clusters.push_back({cluster.textStart, cluster.textEnd, cluster.glyphStart, cluster.glyphEnd, cluster.sourceRange});
    }

    double cursorX = originX;
    double cursorY = baselineY;
    bool hasGlyph = false;
    bool allGlyphIdsResolved = !run.glyphs.empty();
    for (size_t i = 0; i < run.glyphs.size(); ++i) {
        const GlyphPosition& glyph = run.glyphs[i];
        GlyphPaintSpan span;
        span.glyphId = glyph.glyphId;
        span.x = cursorX + glyph.xOffset;
        span.y = cursorY + glyph.yOffset;
        span.xAdvance = glyph.xAdvance;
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
}

}
