//
//  GlyphRunPaint.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

//
//  GlyphRunPaint.h
//  Markline
//

#ifndef GlyphRunPaint_h
#define GlyphRunPaint_h

#include "TextShaper.h"
#include "RenderTypes.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace md {

struct InlineFrameItem;

// Absolute paint positions already include both shaping advances. Retain the
// horizontal advance for selection bounds; no per-glyph vertical advance is needed.
struct GlyphPaintSpan {
    uint32_t glyphId = 0;
    double x = 0.0;
    double y = 0.0;
    double xAdvance = 0.0;
    SourceRange sourceRange;
};

// Paint and selection consume UTF-8/glyph ranges. Full platform-coordinate
// mappings remain available through ShapedTextRun::writeClusterMappings.
struct GlyphPaintCluster {
    uint32_t utf8Start = 0;
    uint32_t utf8End = 0;
    uint32_t glyphStart = 0;
    uint32_t glyphEnd = 0;
    SourceRange sourceRange;

    GlyphPaintCluster() = default;
    GlyphPaintCluster(size_t start, size_t end, size_t firstGlyph, size_t lastGlyph, SourceRange source = {})
        : utf8Start(checkedClusterIndex(start)), utf8End(checkedClusterIndex(end)),
          glyphStart(checkedClusterIndex(firstGlyph)), glyphEnd(checkedClusterIndex(lastGlyph)), sourceRange(source) {}
};

struct GlyphRunPaintContract {
    FrameTextPaintData textPaint;
    GlyphRunPaintContract() { textPaint.fontSize = 10.0; }
    TextDirection direction = TextDirection::LeftToRight;
    double originX = 0.0;
    double baselineY = 0.0;
    double advanceX = 0.0;
    double advanceY = 0.0;
    SourceRange sourceRange;
    std::vector<GlyphPaintSpan> glyphs;
    std::vector<GlyphPaintCluster> clusters;
    bool hasResolvedGlyphIds = false;

    bool empty() const;
    bool requiresPlatformTextFallback() const;
    // Concatenate compatible adjacent LTR runs; glyph coordinates stay absolute.
    void append(const GlyphRunPaintContract& next);
    // Rebuild private construction data without discarding reusable vector capacity.
    void reset(const ShapedTextRun& run, const TextShaperOptions& options, double originX, double baselineY);
    // Project the local cluster of an immutable shared runtime run.
    void reset(const InlineFrameItem& item, const TextShaperOptions& options, double originX, double baselineY);
    static GlyphRunPaintContract build(const ShapedTextRun& run, const TextShaperOptions& options = TextShaperOptions(), double originX = 0.0,
        double baselineY = 0.0);
};

// Fully resolved input for a platform glyph sink. RenderPlanPainter creates
// this request so platform adapters never need to inspect render commands.
// Presentation-only alpha. Source coordinates bind animation across publications.
struct GlyphOpacityRange {
    SourceRange source;
    double alpha = 1.0;
};

inline double glyphOpacity(const std::vector<GlyphOpacityRange>& ranges, SourceRange source) {
    if (!source.isValid()) return 1.0;
    double alpha = 1.0;
    // Playback emits disjoint ranges in source order. Skip the stable prefix
    // logarithmically, including when a caller selects a high reveal rate.
    auto range = std::upper_bound(ranges.begin(), ranges.end(), source.start,
        [](int start, const GlyphOpacityRange& value) { return start < value.source.end; });
    for (; range != ranges.end() && range->source.start < source.end; ++range)
        alpha = std::min(alpha, range->alpha);
    return std::max(0.0, std::min(1.0, alpha));
}

struct GlyphRunPaintRequest {
    std::shared_ptr<const GlyphRunPaintContract> run;
    std::string stableFontId;
    uint64_t fontGeneration = 0;
    uint64_t providerRolloverGeneration = 0;
    uint64_t providerRolloverSequence = 0;
    bool containsColorGlyphs = false;
    double originX = 0.0;
    double originY = 0.0;
    // Half-open glyph batch; the immutable run and its source geometry stay shared.
    bool participatesInTextFade = true;
    size_t glyphBegin = 0;
    size_t glyphEnd = std::numeric_limits<size_t>::max();

    bool valid() const;
};

} 

#endif
