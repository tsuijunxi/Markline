//
//  TextShaper.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

//
//  TextShaper.h
//  Markline
//

#ifndef TextShaper_h
#define TextShaper_h

#include "InlineItem.h"
#include "FontTypes.h"

#include <cstdint>
#include <functional>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace md {

struct GlyphPosition {
    uint32_t glyphId = 0;
    // Only set for glyph 0 emitted by the explicit missing-character policy.
    bool notdefFallback = false;
    double xOffset = 0.0;
    double yOffset = 0.0;
    double xAdvance = 0.0;
    double yAdvance = 0.0;
    SourceRange sourceRange;
};

// Cluster offsets are local to a run, not process-sized addresses.
inline uint32_t checkedClusterIndex(size_t value) {
    if (value > std::numeric_limits<uint32_t>::max()) throw std::length_error("cluster index exceeds 32-bit range");
    return static_cast<uint32_t>(value);
}

inline uint32_t checkedClusterIndexAdd(uint32_t value, size_t offset) {
    if (offset > std::numeric_limits<uint32_t>::max() - value) throw std::length_error("cluster index addition exceeds 32-bit range");
    return value + static_cast<uint32_t>(offset);
}

struct TextCluster {
    uint32_t textStart = 0;
    uint32_t textEnd = 0;
    uint32_t glyphStart = 0;
    uint32_t glyphEnd = 0;
    SourceRange sourceRange;

    TextCluster() = default;
    TextCluster(size_t start, size_t end, size_t firstGlyph, size_t lastGlyph, SourceRange source = {})
        : textStart(checkedClusterIndex(start)), textEnd(checkedClusterIndex(end)),
          glyphStart(checkedClusterIndex(firstGlyph)), glyphEnd(checkedClusterIndex(lastGlyph)), sourceRange(source) {}
};

struct TextClusterMapping {
    static TextClusterMapping single(const std::string& text, SourceRange sourceRange, size_t glyphCount);
    size_t clusterIndex = 0;
    size_t utf8Start = 0;
    size_t utf8End = 0;
    size_t utf16Start = 0;
    size_t utf16End = 0;
    size_t scalarStart = 0;
    size_t scalarEnd = 0;
    size_t graphemeStart = 0;
    size_t graphemeEnd = 0;
    size_t glyphStart = 0;
    size_t glyphEnd = 0;
    SourceRange sourceRange;
};

struct ShapedTextRun {
    std::string text;
    TextDirection direction = TextDirection::LeftToRight;
    std::vector<GlyphPosition> glyphs;
    std::vector<TextCluster> clusters;
    double advanceX = 0.0;
    double advanceY = 0.0;
    TextVerticalMetrics verticalMetrics;

    bool empty() const;
    double advanceForCluster(const TextCluster& cluster) const;
    // Replace mappings while retaining the caller's buffer capacity.
    void writeClusterMappings(std::vector<TextClusterMapping>& mappings) const;
    // Build one retained cluster without allocating an intermediate item array.
    InlineItem itemForCluster(const InlineItem& item, const TextCluster& cluster) const;
    // Storage must be a distinct, unused slot retained by its shared owner.
    InlineItem itemForCluster(const InlineItem& item, const TextCluster& cluster,
        std::shared_ptr<ShapedTextRun> storage) const;
    std::vector<InlineItem> splitInlineItem(const InlineItem& item) const;
};

struct TextShaperOptions {
    std::string fontName;
    int fontStyle = 0;
    int fontSize = 10;
    std::string language;
    TextDirection direction = TextDirection::LeftToRight;
    std::vector<OpenTypeFeature> features;
    std::shared_ptr<const std::vector<double>> horizontalAdvances;

    std::string featurePolicyKey() const;
};

using GlyphAdvanceFunc = std::function<double(int32_t codePoint)>;

class TextShaper {
public:
    virtual ~TextShaper() = default;
    virtual ShapedTextRun shape(const InlineItem& item, const TextShaperOptions& options) const = 0;
};

class FallbackTextShaper : public TextShaper {
public:
    explicit FallbackTextShaper(GlyphAdvanceFunc advanceFunc = GlyphAdvanceFunc());
    ShapedTextRun shape(const InlineItem& item, const TextShaperOptions& options) const override;

private:
    GlyphAdvanceFunc advanceFunc;
};

}

#endif
