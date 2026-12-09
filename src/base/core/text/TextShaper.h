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
#include <string>
#include <vector>

namespace md {

struct GlyphPosition {
    uint32_t glyphId = 0;
    double xOffset = 0.0;
    double yOffset = 0.0;
    double xAdvance = 0.0;
    double yAdvance = 0.0;
    SourceRange sourceRange;
    // Only set for glyph 0 emitted by the explicit missing-character policy.
    bool notdefFallback = false;
};

struct TextCluster {
    size_t textStart = 0;
    size_t textEnd = 0;
    size_t glyphStart = 0;
    size_t glyphEnd = 0;
    SourceRange sourceRange;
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
    double advanceBeforeCluster(size_t clusterIndex) const;
    double advanceForCluster(const TextCluster& cluster) const;
    SourceRange sourceRangeAtAdvance(double x) const;
    std::vector<TextClusterMapping> clusterMappings() const;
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
