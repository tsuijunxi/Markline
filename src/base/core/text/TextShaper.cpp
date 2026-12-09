//
//  TextShaper.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

//
//  TextShaper.cpp
//  Markline
//

#include "TextShaper.h"

#include "UnicodeUtil.h"
#include "UnicodePositionMap.h"

#include <algorithm>

namespace md {

bool ShapedTextRun::empty() const {
    return glyphs.empty() && clusters.empty();
}

double ShapedTextRun::advanceBeforeCluster(size_t clusterIndex) const {
    double advance = 0.0;
    const size_t safeClusterIndex = std::min(clusterIndex, clusters.size());
    for (size_t i = 0; i < safeClusterIndex; ++i) {
        advance += advanceForCluster(clusters[i]);
    }
    return advance;
}

double ShapedTextRun::advanceForCluster(const TextCluster& cluster) const {
    double advance = 0.0;
    const size_t glyphEnd = std::min(cluster.glyphEnd, glyphs.size());
    for (size_t glyphIndex = cluster.glyphStart; glyphIndex < glyphEnd; ++glyphIndex) {
        advance += glyphs[glyphIndex].xAdvance;
    }
    return advance;
}

SourceRange ShapedTextRun::sourceRangeAtAdvance(double x) const {
    if (clusters.empty()) return SourceRange();
    if (x <= 0.0) return clusters.front().sourceRange;

    double cursor = 0.0;
    for (const auto& cluster : clusters) {
        const double advance = advanceForCluster(cluster);
        if (x < cursor + advance) return cluster.sourceRange;
        cursor += advance;
    }
    return clusters.back().sourceRange;
}

std::vector<TextClusterMapping> ShapedTextRun::clusterMappings() const {
    std::vector<TextClusterMapping> mappings;
    writeClusterMappings(mappings);
    return mappings;
}

TextClusterMapping TextClusterMapping::single(const std::string& text, SourceRange sourceRange, size_t glyphCount) {
    TextClusterMapping mapping;
    mapping.utf8End = text.size(); mapping.glyphEnd = glyphCount; mapping.sourceRange = sourceRange;
    size_t utf16Units = 0;
    if (!text.empty() && text.size() <= 4) {
        if (text.size() == 1 && static_cast<unsigned char>(text.front()) < 0x80) utf16Units = 1;
        else {
            const auto scalars = decodeUtf8(text);
            if (scalars.size() == 1 && scalars.front().valid) utf16Units = scalars.front().value > 0xffff ? 2 : 1;
        }
    }
    if (utf16Units) {
        mapping.utf16End = utf16Units; mapping.scalarEnd = mapping.graphemeEnd = 1;
    } else {
        const auto positions = UnicodePositionMap::build(text);
        const auto range = positions.platformRangeForUtf8({0, static_cast<int>(text.size())});
        mapping.utf16End = range.iosUtf16End; mapping.scalarEnd = range.scalarEnd; mapping.graphemeEnd = range.graphemeEnd;
    }
    return mapping;
}

void ShapedTextRun::writeClusterMappings(std::vector<TextClusterMapping>& mappings) const {
    mappings.clear();
    if (clusters.size() == 1 && clusters.front().textStart == 0 && clusters.front().textEnd == text.size()) {
        auto mapping = TextClusterMapping::single(text, clusters.front().sourceRange, clusters.front().glyphEnd);
        mapping.glyphStart = clusters.front().glyphStart;
        mappings.push_back(mapping);
        return;
    }
    const UnicodePositionMap positionMap = UnicodePositionMap::build(text);
    mappings.reserve(clusters.size());
    for (size_t i = 0; i < clusters.size(); ++i) {
        const TextCluster& cluster = clusters[i];
        TextClusterMapping mapping;
        mapping.clusterIndex = i;
        mapping.utf8Start = cluster.textStart;
        mapping.utf8End = cluster.textEnd;
        const PlatformTextRange platformRange = positionMap.platformRangeForUtf8({static_cast<int>(cluster.textStart), static_cast<int>(cluster.textEnd)});
        mapping.utf16Start = platformRange.iosUtf16Start;
        mapping.utf16End = platformRange.iosUtf16End;
        mapping.scalarStart = platformRange.scalarStart;
        mapping.scalarEnd = platformRange.scalarEnd;
        mapping.graphemeStart = platformRange.graphemeStart;
        mapping.graphemeEnd = platformRange.graphemeEnd;
        mapping.glyphStart = cluster.glyphStart;
        mapping.glyphEnd = cluster.glyphEnd;
        mapping.sourceRange = cluster.sourceRange;
        mappings.push_back(mapping);
    }
}

InlineItem ShapedTextRun::itemForCluster(const InlineItem& item, const TextCluster& cluster) const {
    return itemForCluster(item, cluster, {});
}

InlineItem ShapedTextRun::itemForCluster(const InlineItem& item, const TextCluster& cluster,
    std::shared_ptr<ShapedTextRun> storage) const {
    if (item.type != InlineItemType::TextRun || cluster.textStart >= item.text.size() || cluster.textEnd <= cluster.textStart) return item;
    const size_t textEnd = std::min(cluster.textEnd, item.text.size());
    InlineItem clusterItem = item.sliceText(cluster.textStart, textEnd);
    clusterItem.width = advanceForCluster(cluster);
    if (item.textSourceRanges.empty()) {
        clusterItem.sourceRange = cluster.sourceRange.isValid() ? cluster.sourceRange : clusterItem.sourceRange;
    }

    auto shapedCluster = storage ? std::move(storage) : std::make_shared<ShapedTextRun>();
    shapedCluster->text = clusterItem.text;
    shapedCluster->direction = direction;
    shapedCluster->advanceX = clusterItem.width;
    shapedCluster->verticalMetrics = verticalMetrics;
    const size_t glyphEnd = std::min(cluster.glyphEnd, glyphs.size());
    const size_t glyphStart = std::min(cluster.glyphStart, glyphEnd);
    shapedCluster->glyphs.insert(shapedCluster->glyphs.end(), glyphs.begin() + glyphStart, glyphs.begin() + glyphEnd);
    if (!item.textSourceRanges.empty()) {
        for (auto& glyph : shapedCluster->glyphs) glyph.sourceRange = clusterItem.sourceRange;
    }
    TextCluster localCluster;
    localCluster.textEnd = clusterItem.text.size();
    localCluster.glyphEnd = shapedCluster->glyphs.size();
    localCluster.sourceRange = clusterItem.sourceRange;
    shapedCluster->clusters.push_back(localCluster);
    clusterItem.shapedText = std::move(shapedCluster);
    return clusterItem;
}

std::vector<InlineItem> ShapedTextRun::splitInlineItem(const InlineItem& item) const {
    std::vector<InlineItem> items;
    if (item.type != InlineItemType::TextRun || clusters.empty()) {
        items.push_back(item);
        return items;
    }
    items.reserve(clusters.size());
    for (const auto& cluster : clusters) {
        if (cluster.textStart >= item.text.size() || cluster.textEnd <= cluster.textStart) continue;
        items.push_back(itemForCluster(item, cluster));
    }

    if (items.empty()) items.push_back(item);
    return items;
}

FallbackTextShaper::FallbackTextShaper(GlyphAdvanceFunc advanceFunc) : advanceFunc(advanceFunc) {}

ShapedTextRun FallbackTextShaper::shape(const InlineItem& item, const TextShaperOptions& options) const {
    ShapedTextRun run;
    run.text = item.text;
    run.direction = options.direction;

    if (item.type != InlineItemType::TextRun || item.text.empty()) {
        return run;
    }

    std::vector<UnicodeCodePoint> codePoints = decodeUtf8(item.text);
    run.glyphs.reserve(codePoints.size());
    run.clusters.reserve(codePoints.size());

    for (const auto& codePoint : codePoints) {
        size_t byteLength = codePoint.length == 0 ? 1 : codePoint.length;
        const SourceRange range = item.sourceRangeForTextRange(codePoint.offset, codePoint.offset + byteLength);

        double advance = advanceFunc ? advanceFunc(codePoint.value) : static_cast<double>(std::max(1, charWidth(codePoint.value)));

        GlyphPosition glyph;
        glyph.glyphId = static_cast<uint32_t>(codePoint.value < 0 ? 0xFFFD : codePoint.value);
        glyph.xAdvance = advance;
        glyph.sourceRange = range;

        TextCluster cluster;
        cluster.textStart = codePoint.offset;
        cluster.textEnd = codePoint.offset + byteLength;
        cluster.glyphStart = run.glyphs.size();
        cluster.glyphEnd = run.glyphs.size() + 1;
        cluster.sourceRange = range;

        run.glyphs.push_back(glyph);
        run.clusters.push_back(cluster);
        run.advanceX += advance;
    }

    return run;
}

std::string TextShaperOptions::featurePolicyKey() const {
    std::string key;
    key.reserve(features.size() * 32);
    for (size_t i = 0; i < features.size(); ++i) {
        if (i > 0) key += ',';
        const OpenTypeFeature& feature = features[i];
        key.append(feature.tag).append(feature.enabled ? "=1@" : "=0@");
        key.append(std::to_string(feature.start)).append(":").append(std::to_string(feature.end));
    }
    return key;
}

}
