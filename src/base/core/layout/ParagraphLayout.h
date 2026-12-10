//
//  ParagraphLayout.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

//
//  ParagraphLayout.h
//  Markline
//

#ifndef ParagraphLayout_h
#define ParagraphLayout_h

#include "InlineItem.h"
#include "TextShaper.h"
#include "BidiResolver.h"
#include "VerticalMetrics.h"
#include <limits>
#include <algorithm>
#include <vector>
#include <utility>

namespace md {

// Style, link and node identity belong to the source inline item, not each glyph cluster.
struct InlineFrameMetadata {
    InlineStyle style;
    HitRegionRole role = HitRegionRoleNone;
    std::string url;
    std::string taskMark;
    std::string stableNodeId;
    std::string interactionOwnerId;
    std::map<std::string, std::string> metadata;

    InlineFrameMetadata() = default;
    explicit InlineFrameMetadata(const InlineItem& item)
        : style(item.style), role(item.role), url(item.url), taskMark(item.taskMark),
          stableNodeId(item.stableNodeId), interactionOwnerId(item.interactionOwnerId), metadata(item.metadata) {}
};

// Keep cluster-local text/advance and immutable glyph ownership; share semantic fields.
struct InlineFrameItem {
    InlineItemType type = InlineItemType::TextRun;
    static constexpr int mappedSourceOffset = std::numeric_limits<int>::min();
    int shapedSourceOffset = 0;
    bool remapGlyphSourceRanges() const { return shapedSourceOffset == mappedSourceOffset; }
    SourceRange bindSource(SourceRange range) const {
        if (remapGlyphSourceRanges()) return sourceRange;
        if (range.isValid()) { range.start += shapedSourceOffset; range.end += shapedSourceOffset; }
        return range;
    }
    std::string text;
    double width = 0.0;
    SourceRange sourceRange;
    std::shared_ptr<const ShapedTextRun> shapedText;
    // A slice aliases the existing immutable runtime run; npos retains whole-run fixtures.
    size_t shapedClusterIndex = std::numeric_limits<size_t>::max();
    std::shared_ptr<const InlineFrameMetadata> metadataOwner;

    InlineFrameItem() = default;
    InlineFrameItem(InlineItem item) {
        auto metadata = std::make_shared<const InlineFrameMetadata>(item);
        *this = InlineFrameItem(std::move(item), std::move(metadata));
    }
    InlineFrameItem(InlineItem&& item, std::shared_ptr<const InlineFrameMetadata> metadata)
        : type(item.type), shapedSourceOffset(item.textSourceRanges.empty() ? 0 : mappedSourceOffset), text(std::move(item.text)), width(item.width),
          sourceRange(item.sourceRange), shapedText(std::move(item.shapedText)), metadataOwner(std::move(metadata)) {}

    bool isClusterSlice() const { return shapedClusterIndex != std::numeric_limits<size_t>::max(); }
    std::pair<size_t, size_t> glyphRange() const {
        if (!shapedText) return {0, 0};
        if (!isClusterSlice()) return {0, shapedText->glyphs.size()};
        if (shapedClusterIndex >= shapedText->clusters.size()) return {0, 0};
        const auto& cluster = shapedText->clusters[shapedClusterIndex];
        const size_t end = std::min(cluster.glyphEnd, shapedText->glyphs.size());
        return {std::min(cluster.glyphStart, end), end};
    }

    const InlineFrameMetadata& semantics() const {
        if (metadataOwner) return *metadataOwner;
        static const InlineFrameMetadata empty;
        return empty;
    }
    bool isAttachment() const { return type == InlineItemType::InlineImage || type == InlineItemType::InlineCustomView; }
};

struct InlineFrame {
    InlineFrameItem item;
    double x = 0.0;
    double y = 0.0;
    double width = 0.0;
    double height = 0.0;
    double depth = 0.0;
    double baseline = 0.0;
    SourceRange sourceRange;
    bool inlineCodeLeadingPadding = false;
    bool inlineCodeTrailingPadding = false;
    // Exact retained font run; source ranges need not uniquely identify a run.
    size_t runtimeIndex = std::numeric_limits<size_t>::max();
    size_t runIndex = std::numeric_limits<size_t>::max();
    size_t decodedTextOffset = std::numeric_limits<size_t>::max();

    bool hasShapedText() const { return item.shapedText && !item.shapedText->empty(); }
    // The retained runtime run may span many frames; item selects the local cluster.
    const ShapedTextRun& shapedText() const {
        static const ShapedTextRun empty;
        return item.shapedText ? *item.shapedText : empty;
    }
};

struct LineFrame {
    std::vector<InlineFrame> children;
    double y = 0.0;
    double width = 0.0;
    double height = 0.0;
    double baseline = 0.0;
    double hangingEnd = 0.0;
    TextVerticalMetrics verticalMetrics;
};

struct ParagraphFrame {
    std::vector<LineFrame> lines;
    double width = 0.0;
    double height = 0.0;
    BidiParagraph bidiParagraph;
};

}

#endif
