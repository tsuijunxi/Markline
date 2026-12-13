//
//  HarfBuzzTextShaper.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "HarfBuzzTextShaper.h"

#include "HarfBuzz.h"
#include "HarfBuzzFont.h"

#include <algorithm>

namespace md {

namespace {

adapters::HarfBuzzShapeOptions makeOptions(const TextShaperOptions& options, const std::string& script) {
    adapters::HarfBuzzShapeOptions result;
    result.fontSize = options.fontSize;
    result.direction = options.direction;
    result.language = options.language;
    result.script = script;
    result.horizontalAdvances = options.horizontalAdvances;
    result.features = options.features;
    return result;
}

std::vector<GlyphRecord> shapeRecords(const std::string& text, const uint8_t* fontData, size_t fontDataSize, unsigned int faceIndex, const TextShaperOptions& options, const std::string& script, TextVerticalMetrics& metrics) {
    return adapters::shapeHarfBuzzText(text, fontData, fontDataSize, faceIndex, makeOptions(options, script), &metrics);
}

}

ShapedTextRun HarfBuzzTextShaper::mapGlyphs(const std::string& text, const std::vector<GlyphRecord>& glyphs, const TextShaperOptions& options,
    SourceRange sourceRange) {
    checkedClusterIndex(text.size());
    checkedClusterIndex(glyphs.size());
    ShapedTextRun run;
    run.text = text;
    run.direction = options.direction;
    if (glyphs.empty()) return run;

    std::vector<size_t> boundaries;
    boundaries.reserve(glyphs.size() + 1);
    for (const auto& glyph : glyphs) {
        boundaries.push_back(std::min<size_t>(glyph.cluster, text.size()));
    }
    boundaries.push_back(text.size());
    std::sort(boundaries.begin(), boundaries.end());
    boundaries.erase(std::unique(boundaries.begin(), boundaries.end()), boundaries.end());

    const auto clusterEnd = [&boundaries, &text](size_t start) {
        const auto next = std::upper_bound(boundaries.begin(), boundaries.end(), start);
        return next == boundaries.end() ? text.size() : *next;
    };

    run.glyphs.reserve(glyphs.size());
    run.clusters.reserve(glyphs.size());
    for (size_t index = 0; index < glyphs.size(); ++index) {
        const auto& record = glyphs[index];
        const size_t start = std::min<size_t>(record.cluster, text.size());
        const size_t end = clusterEnd(start);
        SourceRange range;
        if (sourceRange.isValid()) {
            range = {sourceRange.start + static_cast<int>(start), sourceRange.start + static_cast<int>(end)};
        }

        GlyphPosition position;
        position.glyphId = record.glyphId;
        position.xAdvance = record.xAdvance;
        position.yAdvance = record.yAdvance;
        position.xOffset = record.xOffset;
        position.yOffset = record.yOffset;
        position.sourceRange = range;
        run.glyphs.push_back(position);
        run.advanceX += record.xAdvance;
        run.advanceY += record.yAdvance;

        if (!run.clusters.empty() && run.clusters.back().textStart == start) {
            run.clusters.back().glyphEnd = checkedClusterIndexAdd(checkedClusterIndex(index), 1);
        } else {
            run.clusters.push_back({start, end, index, index + 1, range});
        }
    }
    return run;
}

ShapedTextRun HarfBuzzTextShaper::shapeFontBlob(
    const std::string& text, const uint8_t* fontData, size_t fontDataSize,
    const TextShaperOptions& options, SourceRange sourceRange) {
    return shapeFontBlob(text, fontData, fontDataSize, options, std::string(), sourceRange);
}

ShapedTextRun HarfBuzzTextShaper::shapeFontBlob(
    const std::string& text, const uint8_t* fontData, size_t fontDataSize,
    const TextShaperOptions& options, const std::string& script,
    SourceRange sourceRange) {
    return shapeFontFace(text, fontData, fontDataSize, 0, options, script, sourceRange);
}

ShapedTextRun HarfBuzzTextShaper::shapeFontFace(
    const std::string& text, const uint8_t* fontData, size_t fontDataSize,
    unsigned int faceIndex, const TextShaperOptions& options,
    const std::string& script, SourceRange sourceRange) {
    TextVerticalMetrics metrics;
    const auto records = shapeRecords(text, fontData, fontDataSize, faceIndex, options, script, metrics);
    auto run = mapGlyphs(text, records, options, sourceRange);
    run.verticalMetrics = metrics;
    return run;
}

ShapedTextRun HarfBuzzTextShaper::shapeFontFace(
    const std::string& text, const HarfBuzzFontHandle& font,
    const TextShaperOptions& options, const std::string& script, SourceRange sourceRange) {
    auto shapeOptions = makeOptions(options, script);
    shapeOptions.face = font.blob.face;
    shapeOptions.variations = font.blob.variations.get();
    shapeOptions.variationOverrides = &font.options.variations;
    shapeOptions.applyFontTracking = font.blob.applyFontTracking;
    TextVerticalMetrics metrics;
    const auto records = adapters::shapeHarfBuzzText(text, font.blob.bytes(), font.blob.byteSize(),
        font.options.faceIndex, shapeOptions, &metrics);
    auto run = mapGlyphs(text, records, options, sourceRange);
    run.verticalMetrics = metrics;
    return run;
}

ShapedTextRun HarfBuzzTextShaper::shapeCachedFontFace(
    const std::string& text, const uint8_t* fontData, size_t fontDataSize,
    unsigned int faceIndex, const TextShaperOptions& options,
    const std::string& script, SourceRange sourceRange,
    const std::string&, uint64_t, std::shared_ptr<const std::vector<uint8_t>>) {
    return shapeFontFace(text, fontData, fontDataSize, faceIndex, options, script, sourceRange);
}

bool HarfBuzzTextShaper::fontCoversCodePoint(const uint8_t* fontData, size_t fontDataSize, int32_t codePoint, unsigned int faceIndex) {
    return adapters::harfBuzzFontCoversCodePoint(fontData, fontDataSize, codePoint, faceIndex);
}

bool HarfBuzzTextShaper::available() {
    return adapters::harfBuzzAvailable();
}

HarfBuzzTextShaper::HarfBuzzTextShaper(GlyphAdvanceFunc fallbackAdvanceFunc) : fallbackAdvanceFunc(std::move(fallbackAdvanceFunc)) {}

ShapedTextRun HarfBuzzTextShaper::shape(const InlineItem& item, const TextShaperOptions& options) const {
    FallbackTextShaper fallback(fallbackAdvanceFunc);
    return fallback.shape(item, options);
}

}
