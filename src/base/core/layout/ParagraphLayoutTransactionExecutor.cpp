//
//  ParagraphLayoutTransactionExecutor.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ParagraphLayoutTransaction.h"
#include "CacheKeyFormatting.h"

#include <algorithm>
#include "DiagnosticTimer.h"
#include <cmath>
#include <limits>
#include <set>

namespace md {

namespace {

std::string directOptionsCacheKey(const ParagraphLayoutTransactionExecutionOptions& options) {
    // Opaque callbacks can be replaced or change captured state in place.
    if (options.textRuntimeProvider || options.currentFontGeneration) return {};
    const auto& runtime = options.textRuntimeOptions;
    const auto& shaping = runtime.shaperOptions;
    const auto& snapshot = options.providerSnapshot;
    std::string key;
    key.reserve(1024 + shaping.features.size() * 32);
    key.append("direct|").push_back(options.requireCurrentProviderSnapshot ? '1' : '0');
    key.push_back(':'); key.push_back(options.useUnicodeLineBreaks ? '1' : '0');
    key.push_back(':'); key.push_back(options.emergencyBreakLongRuns ? '1' : '0');
    key.push_back(':'); key.push_back(options.requireCommittedShaping ? '1' : '0');
    const auto appendFont = [&key](const FontFallbackCandidate& font) {
        key.push_back('|');
        cachekey::appendQuoted(key, font.familyName);
        key.append(":").append(std::to_string(font.fontStyle)).append(":").append(std::to_string(font.fontSize));
        key.append(":").append(std::to_string(static_cast<int>(font.role)));
    };
    appendFont(runtime.fallbackOptions.primaryFont);
    appendFont(runtime.fallbackOptions.fallbackFont);
    appendFont(runtime.fallbackOptions.emojiFont);
    key.push_back('|');
    cachekey::appendQuoted(key, shaping.fontName);
    key.append(":").append(std::to_string(shaping.fontStyle)).append(":").append(std::to_string(shaping.fontSize)).append(":");
    cachekey::appendQuoted(key, shaping.language);
    key.append(":").append(std::to_string(static_cast<int>(shaping.direction))).append("|").append(std::to_string(shaping.features.size()));
    for (const auto& feature : shaping.features) {
        key.push_back('|');
        cachekey::appendQuoted(key, feature.tag);
        key.push_back(':'); key.push_back(feature.enabled ? '1' : '0');
        key.append(":").append(std::to_string(feature.start)).append(":").append(std::to_string(feature.end));
    }
    key.push_back('|'); key.push_back(shaping.horizontalAdvances ? '1' : '0');
    if (shaping.horizontalAdvances) {
        key.append(":").append(std::to_string(shaping.horizontalAdvances->size()));
        for (double advance : *shaping.horizontalAdvances) {
            key.push_back(':');
            cachekey::appendDouble(key, advance);
        }
    }
    // paragraphBidi and paragraphTextOffset are replaced from the request below.
    key.append("|").append(std::to_string(static_cast<int>(runtime.platform)));
    key.push_back(':'); key.push_back(runtime.allowFallbackShaper ? '1' : '0');
    key.push_back(':'); key.push_back(runtime.requireRealShaping ? '1' : '0');
    key.append(":").append(std::to_string(runtime.fontGeneration)).append(":").append(std::to_string(runtime.maxBlobCacheEntries));
    key.append(":").append(std::to_string(runtime.maxCoverageCacheEntries)).append(":").append(std::to_string(runtime.maxShapingCacheEntries));
    key.append(":").append(std::to_string(runtime.maxFallbackPlanCacheEntries)).append(":").append(std::to_string(runtime.maxBlobCacheBytes));
    key.append(":").append(std::to_string(runtime.maxCoverageCacheBytes)).append(":").append(std::to_string(runtime.maxShapingCacheBytes));
    key.append(":").append(std::to_string(runtime.maxFallbackPlanCacheBytes));
    key.append("|").append(std::to_string(static_cast<int>(snapshot.platform)));
    for (const auto* field : {&snapshot.fontProvider, &snapshot.shapingProvider, &snapshot.shapingVersion,
                             &snapshot.bidiProvider, &snapshot.bidiVersion, &snapshot.fontEnvironmentId,
                             &snapshot.deviceIdentity, &snapshot.fontCatalogFingerprint}) {
        key.push_back(':');
        cachekey::appendQuoted(key, *field);
    }
    key.append(":").append(std::to_string(snapshot.fontCatalogSnapshotGeneration)).append(":");
    cachekey::appendQuoted(key, snapshot.fontCatalogSnapshotDigest);
    key.push_back(':');
    cachekey::appendQuoted(key, snapshot.captureSource);
    key.push_back(':'); key.push_back(snapshot.capturedAtRuntime ? '1' : '0');
    return key;
}

ParagraphLayoutTransactionIssue makeExecutionIssue(ParagraphLayoutTransactionIssueKind kind, IssueSeverity severity, const std::string& message, SourceRange sourceRange = SourceRange()) {
    ParagraphLayoutTransactionIssue issue;
    issue.kind = kind;
    issue.severity = severity;
    issue.message = message;
    issue.sourceRange = sourceRange;
    return issue;
}

bool executionRequestHasContent(const ParagraphLayoutTransactionRequest& request) {
    const auto& items = request.items;
    return std::any_of(items.begin(), items.end(), [](const InlineItem& item) {
        return (item.type == InlineItemType::TextRun && !item.text.empty()) || item.type == InlineItemType::Glue || item.isAttachment();
    });
}

bool executionRequestDimensionsReady(const ParagraphLayoutTransactionRequest& request) {
    return std::isfinite(request.maxWidth) && request.maxWidth > 0.0 && std::isfinite(request.lineHeight) && request.lineHeight > 0.0 &&
        std::isfinite(request.tabWidth) && request.tabWidth >= 0.0;
}

uint64_t effectiveFontGeneration(const ParagraphLayoutTransactionRequest& request) {
    return request.fontGeneration == 0 ? request.generation : request.fontGeneration;
}

bool fontGenerationIsCurrent(const ParagraphLayoutTransactionRequest& request, const ParagraphLayoutTransactionExecutionOptions& options) {
    return !options.currentFontGeneration || options.currentFontGeneration() == effectiveFontGeneration(request);
}

bool providerSnapshotIsCurrent(const ParagraphLayoutTransactionRequest& request, const ParagraphLayoutTransactionExecutionOptions& options) {
    if (!options.requireCurrentProviderSnapshot) return true;
    const uint64_t currentGeneration = options.currentFontGeneration ? options.currentFontGeneration() : effectiveFontGeneration(request);
    return PlatformFontBridge::isSnapshotCurrent(options.providerSnapshot, currentGeneration) &&
           options.providerSnapshot.fontCatalogSnapshotGeneration == effectiveFontGeneration(request);
}

bool providerGenerationIsCurrent(uint64_t providerGeneration, const ParagraphLayoutTransactionRequest& request) {
    return providerGeneration == 0 || effectiveFontGeneration(request) >= providerGeneration;
}

struct TransactionClusterUnit {
    InlineFrameItem item;
    // Attachment dimensions are layout inputs, not retained cluster metadata.
    double attachmentHeight = 0.0;
    double attachmentDepth = 0.0;
    size_t runtimeIndex = std::numeric_limits<size_t>::max();
    size_t runIndex = std::numeric_limits<size_t>::max();
    size_t logicalStart = 0;
    size_t logicalEnd = 0;
    size_t paragraphTextStart = 0;
    size_t paragraphTextEnd = 0;
    unsigned int level = 0;
    size_t visualOrder = std::numeric_limits<size_t>::max();
    bool allowBreakAfter = false;
    bool mustBreakAfter = false;
};

struct ParagraphTextSpan {
    size_t start = 0;
    size_t end = 0;
};

struct ParagraphBidiContext {
    std::string text;
    std::vector<ParagraphTextSpan> itemSpans;
    FriBidiResolver::PreparedParagraph bidi;
};

const std::string& bidiTextForItem(const InlineItem& item) {
    static const std::string space = " ";
    static const std::string newline = "\n";
    static const std::string objectReplacement = "\xEF\xBF\xBC";
    static const std::string empty;
    switch (item.type) {
        case InlineItemType::TextRun: return item.text;
        case InlineItemType::Glue: return item.text.empty() ? space : item.text;
        case InlineItemType::SoftBreak: return newline;
        case InlineItemType::HardBreak: return item.text.empty() ? newline : item.text;
        case InlineItemType::InlineImage:
        case InlineItemType::InlineCustomView: return objectReplacement;
        case InlineItemType::Penalty: return empty;
    }
    return empty;
}

ParagraphBidiContext makeParagraphBidiContext(const std::vector<InlineItem>& items) {
    ParagraphBidiContext context;
    context.itemSpans.reserve(items.size());
    size_t textBytes = 0;
    for (const InlineItem& item : items) textBytes += bidiTextForItem(item).size();
    context.text.reserve(textBytes);
    for (const InlineItem& item : items) {
        ParagraphTextSpan span;
        span.start = context.text.size();
        context.text.append(bidiTextForItem(item));
        span.end = context.text.size();
        context.itemSpans.push_back(span);
    }
    if (!context.text.empty()) {
        FriBidiResolver resolver;
        context.bidi = resolver.prepare(context.text);
    }
    return context;
}

void reorderUnitsByLevels(std::vector<TransactionClusterUnit*>& units, size_t count) {
    if (count == 0) return;
    unsigned int maximum = 0;
    unsigned int lowestOdd = 255;
    for (size_t i = 0; i < count; ++i) {
        const auto& unit = *units[i];
        maximum = std::max(maximum, unit.level);
        if ((unit.level & 1u) != 0u) lowestOdd = std::min(lowestOdd, unit.level);
    }
    if (lowestOdd == 255) return;
    for (unsigned int level = maximum; level >= lowestOdd; --level) {
        size_t start = 0;
        while (start < count) {
            while (start < count && units[start]->level < level) ++start;
            size_t end = start;
            while (end < count && units[end]->level >= level) ++end;
            if (end > start) std::reverse(units.begin() + start, units.begin() + end);
            start = end;
        }
        if (level == 0) break;
    }
}

void reorderUnitsVisually(std::vector<TransactionClusterUnit*>& units, size_t count, const ParagraphBidiContext& context) {
    if (count == 0) return;
    size_t textStart = context.text.size();
    size_t textEnd = 0;
    for (size_t i = 0; i < count; ++i) {
        const auto& unit = *units[i];
        if (unit.paragraphTextEnd <= unit.paragraphTextStart) continue;
        textStart = std::min(textStart, unit.paragraphTextStart);
        textEnd = std::max(textEnd, unit.paragraphTextEnd);
    }
    std::vector<size_t> visualOffsets;
    if (textStart >= textEnd || !context.bidi.reorderLine(textStart, textEnd, visualOffsets)) {
        reorderUnitsByLevels(units, count);
        return;
    }
    std::vector<std::pair<size_t, size_t>> ranks;
    ranks.reserve(visualOffsets.size());
    for (size_t index = 0; index < visualOffsets.size(); ++index) ranks.emplace_back(visualOffsets[index], index);
    std::sort(ranks.begin(), ranks.end());
    for (size_t i = 0; i < count; ++i) {
        auto& unit = *units[i];
        unit.visualOrder = std::numeric_limits<size_t>::max();
        auto position = std::lower_bound(ranks.begin(), ranks.end(), std::make_pair(unit.paragraphTextStart, size_t{0}));
        for (; position != ranks.end() && position->first < unit.paragraphTextEnd; ++position) unit.visualOrder = std::min(unit.visualOrder, position->second);
    }
    const auto visualOrder = [](const auto& left, const auto& right) {
        return left->visualOrder < right->visualOrder;
    };
    const auto end = units.begin() + count;
    if (!std::is_sorted(units.begin(), end, visualOrder)) {
        std::stable_sort(units.begin(), end, visualOrder);
    }
}

double unitAdvance(const TransactionClusterUnit& unit) {
    if (unit.item.shapedText && !unit.item.isClusterSlice()) return std::max(0.0, unit.item.shapedText->advanceX);
    return std::max(0.0, unit.item.width);
}

// This path examines every cluster; avoid a string/strlen call for one byte.
bool isCharacter(TextSlice text, char character) {
    return text.size() == 1 && text.data()[0] == character;
}

bool isBreakableSpace(const TransactionClusterUnit& unit) {
    const auto text = unit.item.text();
    return unit.allowBreakAfter && !unit.item.semantics().style.code && (isCharacter(text, ' ') || isCharacter(text, '\t'));
}

void resolveTabAdvance(TransactionClusterUnit& unit, double x, double tabWidth) {
    if (tabWidth > 0.0 && unit.item.type == InlineItemType::Glue && isCharacter(unit.item.text(), '\t')) {
        const double remainder = std::fmod(std::max(0.0, x), tabWidth);
        unit.item.width = tabWidth - remainder;
    }
}

double lineUnitsWidth(std::vector<TransactionClusterUnit*>& units, double tabWidth) {
    double width = 0.0;
    for (size_t i = 0; i < units.size(); ++i) {
        const bool code = units[i]->item.semantics().style.code;
        const bool previousCode = i > 0 && units[i - 1]->item.semantics().style.code;
        const bool nextCode = i + 1 < units.size() && units[i + 1]->item.semantics().style.code;
        if (code && !previousCode) {
            width += kInlineCodeOuterSpacing + kInlineCodeHorizontalPadding;
        }
        resolveTabAdvance(*units[i], width, tabWidth);
        width += unitAdvance(*units[i]);
        if (code && !nextCode) {
            width += kInlineCodeHorizontalPadding + kInlineCodeOuterSpacing;
        }
    }
    return width;
}

void updateLineBreakState(std::vector<TransactionClusterUnit*>& units, double& width, size_t& lastBreakCount, double tabWidth) {
    width = lineUnitsWidth(units, tabWidth);
    lastBreakCount = 0;
    for (size_t i = 0; i < units.size(); ++i) {
        if (units[i]->allowBreakAfter) lastBreakCount = i + 1;
    }
}

TextVerticalMetrics unitVerticalMetrics(const TransactionClusterUnit& unit, double lineHeight) {
    if (unit.item.isAttachment()) {
        TextVerticalMetrics metrics;
        metrics.ascent = unit.attachmentHeight;
        metrics.descent = unit.attachmentDepth;
        metrics.lineHeight = metrics.ascent + metrics.descent;
        metrics.baseline = metrics.ascent;
        metrics.source = VerticalMetricsSource::Custom;
        return metrics;
    }
    const double requestedHeight = lineHeight * unit.item.semantics().style.fontScale();
    if (unit.item.shapedText && unit.item.shapedText->verticalMetrics.isValid()) {
        return VerticalMetricsResolver::normalize(unit.item.shapedText->verticalMetrics, requestedHeight);
    }
    return VerticalMetricsResolver::fallback(requestedHeight);
}

void appendTransactionLine(ParagraphFrame& paragraph, std::vector<TransactionClusterUnit*>&& units, double lineHeight, double maxWidth, Align align, const ParagraphBidiContext& context, bool wrapLines, size_t count = std::numeric_limits<size_t>::max()) {
    count = std::min(count, units.size());
    if (count == 0) return;
    double trailingSpaceWidth = 0.0;
    if (context.bidi.paragraph.baseDirection != TextDirection::RightToLeft) {
        for (size_t i = count; i > 0 && isBreakableSpace(*units[i - 1]); --i) trailingSpaceWidth += unitAdvance(*units[i - 1]);
    }
    reorderUnitsVisually(units, count, context);
    LineFrame line;
    line.children.reserve(count);
    line.y = paragraph.height;
    double ascent = 0.0, descent = 0.0;
    VerticalMetricsSource source = VerticalMetricsSource::Fallback;
    for (size_t i = 0; i < count; ++i) {
        const auto& unit = *units[i];
        if (unit.item.type != InlineItemType::TextRun && !unit.item.isAttachment()) continue;
        const auto metrics = unitVerticalMetrics(unit, lineHeight);
        const double shift = unit.item.semantics().style.baselineOffset(lineHeight);
        ascent = std::max(ascent, metrics.baseline - shift);
        descent = std::max(descent, metrics.lineHeight - metrics.baseline + shift);
        if (metrics.source != VerticalMetricsSource::Fallback) source = metrics.source;
    }
    TextVerticalMetrics metrics;
    metrics.ascent = ascent;
    metrics.descent = descent;
    metrics.source = source;
    line.verticalMetrics = VerticalMetricsResolver::normalize(metrics, lineHeight);
    line.height = line.verticalMetrics.lineHeight;
    line.baseline = line.verticalMetrics.baseline;
    double x = 0.0;
    bool previousCode = false;
    for (size_t i = 0; i < count; ++i) {
        auto& unit = *units[i];
        const bool code = unit.item.semantics().style.code;
        const bool leadingCodePadding = code && !previousCode;
        const bool trailingCodePadding = code && (i + 1 == count || !units[i + 1]->item.semantics().style.code);
        line.children.emplace_back();
        auto& frame = line.children.back();
        frame.runtimeIndex = unit.runtimeIndex;
        frame.runIndex = unit.runIndex;
        frame.decodedTextOffset = unit.paragraphTextStart;
        frame.inlineCodeLeadingPadding = leadingCodePadding;
        frame.inlineCodeTrailingPadding = trailingCodePadding;
        frame.x = x + (leadingCodePadding ? kInlineCodeOuterSpacing + kInlineCodeHorizontalPadding : 0.0);
        const double baseline = line.y + line.baseline + unit.item.semantics().style.baselineOffset(lineHeight);
        frame.baseline = static_cast<float>(baseline);
        // Recompute these few scalar values; only final frame geometry is retained.
        const auto unitMetrics = unitVerticalMetrics(unit, lineHeight);
        frame.y = static_cast<float>(baseline - unitMetrics.baseline);
        const double advance = unitAdvance(unit) + (leadingCodePadding ? kInlineCodeOuterSpacing + kInlineCodeHorizontalPadding : 0.0) +
            (trailingCodePadding ? kInlineCodeHorizontalPadding + kInlineCodeOuterSpacing : 0.0);
        frame.width = static_cast<float>(advance);
        frame.height = unit.item.isAttachment() ? unit.attachmentHeight : unitMetrics.lineHeight;
        frame.depth = unit.item.isAttachment() ? unit.attachmentDepth : 0.0;
        frame.item = std::move(unit.item);
        x += advance;
        previousCode = code;
    }
    line.width = x;
    // Trailing spaces retain source/selection geometry but do not move visible text away from its flush edge.
    const double remaining = std::max(0.0, maxWidth - (line.width - trailingSpaceWidth));
    double offset = 0.0;
    if (align == Align::Center) offset = remaining * 0.5;
    else if (align == Align::Right || (align == Align::Natural && context.bidi.paragraph.baseDirection == TextDirection::RightToLeft)) offset = remaining;
    if (offset > 0.0) for (InlineFrame& child : line.children) child.x += offset;
    // Auto-wrapped layout measures content, not discarded end-of-line spaces.
    // Non-wrapping measurement still includes every advance (including spaces).
    paragraph.width = std::max(paragraph.width, wrapLines ? line.width - trailingSpaceWidth : line.width);
    paragraph.height += line.height;
    paragraph.lines.push_back(std::move(line));
}

// Emergency wrapping may split a long word, but must retain grapheme safety
// and the Unicode punctuation rules at either side. Ideographs isolate those
// edge rules from the unbreakable word itself; this runs only on the emergency path.
bool emergencyBoundaryAllowed(const TransactionClusterUnit& left, const TransactionClusterUnit& right) {
    const auto a = left.item.text();
    const auto b = right.item.text();
    const auto join = [](TextSlice left, TextSlice right) {
        std::string text;
        text.reserve(left.size() + right.size());
        text.append(left.data(), left.size());
        text.append(right.data(), right.size());
        return text;
    };
    if (!a.empty() && !b.empty() && !LineBreakResolver::isClusterSafeOffset(join(a, b), a.size())) return false;
    const std::string ideograph = "\xE4\xB8\xAD";
    const auto allowed = [](const std::string& text, size_t offset) {
        const auto breaks = LineBreakResolver::collectClusterSafe(text);
        return std::any_of(breaks.begin(), breaks.end(), [offset](const BreakOpportunity& point) {
            return point.offset == offset && point.strength != BreakStrength::None;
        });
    };
    return (a.empty() || allowed(join(a, {ideograph.data(), ideograph.size()}), a.size())) &&
           (b.empty() || allowed(join({ideograph.data(), ideograph.size()}, b), ideograph.size()));
}

ParagraphFrame layoutTransactionClusters(const std::shared_ptr<const std::vector<FontFallbackRuntimeResult>>& runtimeOwner, const std::vector<InlineItem>& requestItems, const ParagraphBidiContext& bidiContext, double maxWidth, double lineHeight, Align align, bool wrapLines, double tabWidth, bool useUnicodeLineBreaks, bool emergencyBreakLongRuns) {
    ParagraphFrame paragraph;
    paragraph.bidiParagraph = bidiContext.bidi.paragraph;
    const auto& runtimes = *runtimeOwner;
    // Style/font runs do not create line-break boundaries. Resolve against the
    // complete visible paragraph, then map its UTF-8 offsets back to shaped clusters.
    const auto paragraphBreaks = wrapLines && useUnicodeLineBreaks
        ? LineBreakResolver::collectClusterSafe(bidiContext.text) : std::vector<BreakOpportunity>();
    const auto applyBreak = [&](TransactionClusterUnit& unit, size_t paragraphOffset) {
        const auto first = std::lower_bound(paragraphBreaks.begin(), paragraphBreaks.end(), paragraphOffset,
            [](const BreakOpportunity& point, size_t offset) { return point.offset < offset; });
        for (auto point = first; point != paragraphBreaks.end() && point->offset == paragraphOffset; ++point) {
            unit.allowBreakAfter = unit.allowBreakAfter || point->strength == BreakStrength::Allow;
            unit.mustBreakAfter = unit.mustBreakAfter || point->strength == BreakStrength::Must;
        }
    };

    std::vector<TransactionClusterUnit> logicalUnits;
    size_t unitCapacity = requestItems.size();
    for (const auto& runtime : runtimes) {
        for (const auto& run : runtime.runs) unitCapacity += std::max<size_t>(1, run.shapingResult().shapedRun.clusters.size());
    }
    logicalUnits.reserve(unitCapacity);
    size_t runtimeIndex = 0;
    size_t sequentialOffset = 0;
    for (size_t itemIndex = 0; itemIndex < requestItems.size(); ++itemIndex) {
        const InlineItem& sourceItem = requestItems[itemIndex];
        const ParagraphTextSpan itemSpan = itemIndex < bidiContext.itemSpans.size() ? bidiContext.itemSpans[itemIndex] : ParagraphTextSpan();
        const auto metadata = std::make_shared<const InlineFrameMetadata>(sourceItem, sourceItem.type != InlineItemType::TextRun);
        if (sourceItem.type != InlineItemType::TextRun || sourceItem.text.empty()) {
            if (sourceItem.type == InlineItemType::Penalty) continue;
            logicalUnits.emplace_back();
            auto& unit = logicalUnits.back();
            unit.item = InlineFrameItem(InlineItem(sourceItem), metadata);
            unit.attachmentHeight = sourceItem.height;
            unit.attachmentDepth = sourceItem.depth;
            unit.logicalStart = sourceItem.sourceRange.isValid() ? static_cast<size_t>(sourceItem.sourceRange.start) : sequentialOffset;
            unit.logicalEnd = sourceItem.sourceRange.isValid() ? static_cast<size_t>(sourceItem.sourceRange.end) : sequentialOffset + 1;
            unit.allowBreakAfter = !useUnicodeLineBreaks && (sourceItem.isAttachment() || sourceItem.type == InlineItemType::SoftBreak || sourceItem.type == InlineItemType::Glue);
            // Match Markline's existing SpecNode rendering semantics: source line
            // breaks remain visible instead of becoming zero-width joins.
            unit.mustBreakAfter = sourceItem.type == InlineItemType::HardBreak || sourceItem.type == InlineItemType::SoftBreak;
            unit.paragraphTextStart = itemSpan.start;
            unit.paragraphTextEnd = itemSpan.end;
            applyBreak(unit, itemSpan.end);
            sequentialOffset = unit.logicalEnd;
            continue;
        }
        if (runtimeIndex >= runtimes.size()) break;
        const size_t currentRuntimeIndex = runtimeIndex++;
        const auto& runtime = runtimes[currentRuntimeIndex];
        for (size_t runIndex = 0; runIndex < runtime.runs.size(); ++runIndex) {
            const auto& run = runtime.runs[runIndex];
            InlineItem shapedItem = sourceItem.sliceText(run.textStart, run.textEnd);
            const auto appendCluster = [&](InlineFrameItem&& clusterItem, size_t localStart, size_t localEnd) {
                logicalUnits.emplace_back();
                auto& unit = logicalUnits.back();
                unit.runtimeIndex = currentRuntimeIndex;
                unit.runIndex = runIndex;
                if (clusterItem.sourceRange.isValid()) {
                    unit.logicalStart = static_cast<size_t>(clusterItem.sourceRange.start);
                    unit.logicalEnd = static_cast<size_t>(clusterItem.sourceRange.end);
                } else {
                    unit.logicalStart = sequentialOffset + run.textStart;
                    unit.logicalEnd = sequentialOffset + run.textEnd;
                }
                unit.level = run.embeddingLevel;
                unit.paragraphTextStart = itemSpan.start + localStart;
                unit.paragraphTextEnd = std::min(itemSpan.end, itemSpan.start + localEnd);
                unit.mustBreakAfter = isCharacter(clusterItem.text(), '\n');
                applyBreak(unit, unit.paragraphTextEnd);
                unit.item = std::move(clusterItem);
            };
            // Alias immutable runtime storage, not the transaction (which owns its frames).
            // This keeps retained frames alive without an ownership cycle or a run copy.
            const auto& shaped = run.shapingResult().shapedRun;
            const auto retainedRun = std::shared_ptr<const ShapedTextRun>(runtimeOwner, &shaped);
            bool emitted = false;
            for (size_t clusterIndex = 0; clusterIndex < shaped.clusters.size(); ++clusterIndex) {
                const auto& cluster = shaped.clusters[clusterIndex];
                if (cluster.textStart >= shapedItem.text.size() || cluster.textEnd <= cluster.textStart) continue;
                const size_t textEnd = std::min<size_t>(cluster.textEnd, shapedItem.text.size());
                InlineFrameItem clusterItem;
                clusterItem.width = shaped.advanceForCluster(cluster);
                clusterItem.sourceRange = shapedItem.sourceRangeForTextRange(cluster.textStart, textEnd);
                clusterItem.shapedSourceOffset = !shapedItem.textSourceRanges.empty() ? InlineFrameItem::mappedSourceOffset : run.sourceRangeOffset;
                const auto sourceRange = run.clusterSourceRange(clusterIndex);
                if (!clusterItem.remapGlyphSourceRanges() && sourceRange.isValid())
                    clusterItem.sourceRange = sourceRange;
                clusterItem.shapedText = retainedRun;
                clusterItem.shapedClusterIndex = clusterIndex;
                clusterItem.metadataOwner = metadata;
                appendCluster(std::move(clusterItem), run.textStart + cluster.textStart, run.textStart + textEnd);
                emitted = true;
            }
            if (!emitted) appendCluster(InlineFrameItem(std::move(shapedItem), metadata), run.textStart, run.textEnd);
        }
        sequentialOffset += sourceItem.text.size();
    }
    const auto logicalOrder = [](const TransactionClusterUnit& a, const TransactionClusterUnit& b) {
        if (a.logicalStart != b.logicalStart) return a.logicalStart < b.logicalStart;
        return a.logicalEnd < b.logicalEnd;
    };
    if (!std::is_sorted(logicalUnits.begin(), logicalUnits.end(), logicalOrder)) {
        std::stable_sort(logicalUnits.begin(), logicalUnits.end(), logicalOrder);
    }

    // Logical storage is finalized above. Only this local pointer list is
    // reordered/carried; each item moves once, into its final line frame.
    std::vector<TransactionClusterUnit*> lineUnits;
    double lineWidth = 0.0;
    size_t lastBreakCount = 0;
    for (auto& unit : logicalUnits) {
        if (isCharacter(unit.item.text(), '\n')) {
            appendTransactionLine(paragraph, std::move(lineUnits), lineHeight, maxWidth, align, bidiContext, wrapLines);
            lineUnits.clear();
            lineWidth = 0.0;
            lastBreakCount = 0;
            continue;
        }
        resolveTabAdvance(unit, lineWidth, tabWidth);
        // The final line frame retains the item and its immutable glyph payload.
        const bool mustBreakAfter = unit.mustBreakAfter;
        const size_t previousBreakCount = lastBreakCount;
        const bool beginsCode = unit.item.semantics().style.code && (lineUnits.empty() || !lineUnits.back()->item.semantics().style.code);
        lineWidth += unitAdvance(unit) + (beginsCode ? 2.0 * (kInlineCodeOuterSpacing + kInlineCodeHorizontalPadding) : 0.0);
        lineUnits.push_back(&unit);
        if (lineUnits.back()->allowBreakAfter) lastBreakCount = lineUnits.size();
        // A trailing breakable space may extend beyond the line's ink width.
        // Wait for the next non-space before wrapping, so a fitting word is not
        // carried to the next line merely because its following space overflows.
        // Tabs advance to a stop. Carry and recompute an overflowing tab;
        // only ordinary spaces may hang past the line's ink width.
        const bool trailingSpace = bidiContext.bidi.paragraph.baseDirection != TextDirection::RightToLeft &&
            isBreakableSpace(unit) && isCharacter(unit.item.text(), ' ');
        if (wrapLines && lineUnits.size() > 1 && lineWidth > maxWidth && !trailingSpace) {
            // A tab is a valid boundary before itself. Carry the tab whole;
            // punctuation emergency rules must not split the preceding word
            // just because the tab's stop exceeds this line's width.
            const bool carryTab = tabWidth > 0.0 && unit.item.type == InlineItemType::Glue && isCharacter(unit.item.text(), '\t');
            const size_t breakCount = carryTab ? lineUnits.size() - 1 :
                (lastBreakCount < lineUnits.size() ? lastBreakCount : previousBreakCount);
            if (breakCount > 0) {
                // Consume only this line; the carried tail stays in logical order.
                appendTransactionLine(paragraph, std::move(lineUnits), lineHeight, maxWidth, align, bidiContext, wrapLines, breakCount);
                lineUnits.erase(lineUnits.begin(), lineUnits.begin() + breakCount);
                updateLineBreakState(lineUnits, lineWidth, lastBreakCount, tabWidth);
            } else if (emergencyBreakLongRuns) {
                size_t emergencyCount = lineUnits.size() - 1;
                while (emergencyCount > 0 && !emergencyBoundaryAllowed(*lineUnits[emergencyCount - 1], *lineUnits[emergencyCount])) --emergencyCount;
                if (emergencyCount > 0) {
                    appendTransactionLine(paragraph, std::move(lineUnits), lineHeight, maxWidth, align, bidiContext, wrapLines, emergencyCount);
                    lineUnits.erase(lineUnits.begin(), lineUnits.begin() + emergencyCount);
                    updateLineBreakState(lineUnits, lineWidth, lastBreakCount, tabWidth);
                }
            }
        }
        if (mustBreakAfter) {
            appendTransactionLine(paragraph, std::move(lineUnits), lineHeight, maxWidth, align, bidiContext, wrapLines);
            lineUnits.clear();
            lineWidth = 0.0;
            lastBreakCount = 0;
        }
    }
    appendTransactionLine(paragraph, std::move(lineUnits), lineHeight, maxWidth, align, bidiContext, wrapLines);
    if (paragraph.lines.empty()) {
        lineUnits.clear();
        lineUnits.reserve(logicalUnits.size());
        for (auto& unit : logicalUnits) lineUnits.push_back(&unit);
        appendTransactionLine(paragraph, std::move(lineUnits), lineHeight, maxWidth, align, bidiContext, wrapLines);
    }
    return paragraph;
}

}

bool ParagraphLayoutTransactionResult::ready() const {
    const bool hasText = std::any_of(request.items.begin(), request.items.end(), [](const InlineItem& item) { return item.type == InlineItemType::TextRun && !item.text.empty(); });
    const bool runtimeReady = executionRequestHasContent(request) && (!hasText || !textRuntimes().empty()) &&
        std::all_of(textRuntimes().begin(), textRuntimes().end(), [](const FontFallbackRuntimeResult& runtime) { return runtime.ready; });
    return published && !cancelledBeforePublish && finalState != ParagraphLayoutTransactionState::Cancelled &&
           runtimeReady && !paragraphFrame.lines.empty() && issues.empty();
}

ParagraphLayoutTransactionExecutor::ParagraphLayoutTransactionExecutor(std::shared_ptr<FontFallbackRuntime> textRuntime) : textRuntime_(textRuntime) {}

ParagraphLayoutTransactionResult ParagraphLayoutTransactionExecutor::execute(const ParagraphLayoutTransactionRequest& request, const ParagraphLayoutTransactionExecutionOptions& options) {
    auto snapshot = executeWithCacheKey(request, options, directOptionsCacheKey(options));
    // Only privately owned results can move into the value API; cached snapshots stay intact.
    if (snapshot.use_count() == 1) return std::move(*snapshot);
    return *snapshot;
}

std::shared_ptr<const ParagraphLayoutTransactionResult> ParagraphLayoutTransactionExecutor::executeInCacheNamespace(const ParagraphLayoutTransactionRequest& request,
    const ParagraphLayoutTransactionExecutionOptions& options, uint64_t cacheNamespace) {
    return executeWithCacheKey(request, options, "runtime|" + std::to_string(cacheNamespace));
}

std::shared_ptr<ParagraphLayoutTransactionResult> ParagraphLayoutTransactionExecutor::executeWithCacheKey(const ParagraphLayoutTransactionRequest& request,
    const ParagraphLayoutTransactionExecutionOptions& options, const std::string& optionsCacheKey) {
    auto snapshot = std::make_shared<ParagraphLayoutTransactionResult>();
    auto& result = *snapshot;
    result.providerRolloverReceipt = options.providerRolloverReceipt;
    result.finalState = ParagraphLayoutTransactionState::Running;
    const bool cacheableOptions = !optionsCacheKey.empty();
    const bool usesCache = cacheableOptions && (request.allowCacheReuse || request.cacheResult);
    const std::string resolvedCacheKey = usesCache ? request.cacheIdentityInNamespace(optionsCacheKey) : std::string();

    if (!textRuntime_ && !options.textRuntimeProvider) {
        result.issues.push_back(makeExecutionIssue(ParagraphLayoutTransactionIssueKind::MissingGlyphBuffer, IssueSeverity::Blocking,
                                          "paragraph transaction has no font fallback runtime", request.sourceRange()));
        result.request = request;
        return snapshot;
    }
    if (!executionRequestHasContent(request) || !executionRequestDimensionsReady(request) || request.transactionId.empty() || request.generation == 0) {
        result.issues.push_back(makeExecutionIssue(ParagraphLayoutTransactionIssueKind::MissingTextRun, IssueSeverity::Blocking,
                                          "paragraph transaction request is incomplete", request.sourceRange()));
        result.request = request;
        return snapshot;
    }
    if (!fontGenerationIsCurrent(request, options) || !providerSnapshotIsCurrent(request, options)) {
        result.publicationOutcome = TextPublicationOutcome::Retry;
        result.issues.push_back(makeExecutionIssue(ParagraphLayoutTransactionIssueKind::GenerationMismatch, IssueSeverity::Blocking,
                                          providerSnapshotIsCurrent(request, options)
                                              ? "paragraph transaction font generation is stale before execution"
                                              : "paragraph transaction provider snapshot is stale before execution",
                                          request.sourceRange()));
        result.request = request;
        return snapshot;
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (request.state == ParagraphLayoutTransactionState::Cancelled || cancelledTransactions_.count(request.transactionId) > 0) {
            result.finalState = ParagraphLayoutTransactionState::Cancelled;
            result.cancelledBeforePublish = true;
            result.request = request;
            return snapshot;
        }
        const auto cached = cacheableOptions && request.allowCacheReuse ? cache_.find(resolvedCacheKey) : cache_.end();
        if (cacheableOptions && request.allowCacheReuse && cached != cache_.end()) {
            if (!providerGenerationIsCurrent(providerGeneration_, request) ||
                !fontGenerationIsCurrent(request, options) || !providerSnapshotIsCurrent(request, options)) {
                result.publicationOutcome = TextPublicationOutcome::Retry;
                result.issues.push_back(makeExecutionIssue(ParagraphLayoutTransactionIssueKind::GenerationMismatch,
                                                  IssueSeverity::Blocking,
                                                  providerSnapshotIsCurrent(request, options)
                                                      ? "paragraph transaction font generation changed before cache reuse"
                                                      : "paragraph transaction provider snapshot changed before cache reuse",
                                                  request.sourceRange()));
                result.request = request;
                return snapshot;
            }
            // Copy the reusable layout, not the old request that would immediately be overwritten.
            // The value result keeps independent frames; immutable glyph/runtime backing is shared.
            const auto& previous = *cached->second;
            result.request = request;
            result.textRuntimeResults = previous.textRuntimeResults;
            result.paragraphFrame = previous.paragraphFrame;
            result.cancelledBeforePublish = previous.cancelledBeforePublish;
            result.published = previous.published;
            result.shapingCommitReady = previous.shapingCommitReady;
            result.bidiCommitReady = previous.bidiCommitReady;
            result.fontFallbackCommitReady = previous.fontFallbackCommitReady;
            result.publicationOutcome = previous.publicationOutcome;
            result.issues = previous.issues;
#if defined(DEBUG) && DEBUG
            result.layoutNanoseconds = previous.layoutNanoseconds;
#endif
            result.finalState = ParagraphLayoutTransactionState::Reused;
            result.cacheHit = true;
            return snapshot;
        }
    }

    result.request = request;
    const auto& requestItems = request.items;
    const ParagraphBidiContext bidiContext = makeParagraphBidiContext(requestItems);
    const auto paragraphBidi = std::make_shared<const BidiParagraph>(bidiContext.bidi.paragraph);
    FontFallbackRuntimeOptions runtimeOptions = options.textRuntimeOptions;
    if (request.fontSize > 0) {
        runtimeOptions.shaperOptions.fontSize = request.fontSize;
        runtimeOptions.shaperOptions.fontStyle = request.fontStyle;
        runtimeOptions.fallbackOptions.primaryFont.fontSize = request.fontSize;
        runtimeOptions.fallbackOptions.primaryFont.fontStyle = request.fontStyle;
        runtimeOptions.fallbackOptions.fallbackFont.fontSize = request.fontSize;
        runtimeOptions.fallbackOptions.fallbackFont.fontStyle = request.fontStyle;
        runtimeOptions.fallbackOptions.emojiFont.fontSize = request.fontSize;
        runtimeOptions.fallbackOptions.emojiFont.fontStyle = request.fontStyle;
    }
    if (!request.fontFamily.empty()) {
        runtimeOptions.shaperOptions.fontName = request.fontFamily;
        runtimeOptions.fallbackOptions.primaryFont.familyName = request.fontFamily;
    }
    runtimeOptions.fontGeneration = effectiveFontGeneration(request);
    runtimeOptions.paragraphBidi = paragraphBidi;
    std::vector<FontFallbackRuntimeResult> runtimeResults;
    runtimeResults.reserve(static_cast<size_t>(std::count_if(requestItems.begin(), requestItems.end(), [](const InlineItem& item) {
        return item.type == InlineItemType::TextRun && !item.text.empty();
    })));
    for (size_t itemIndex = 0; itemIndex < requestItems.size(); ++itemIndex) {
        const InlineItem& item = requestItems[itemIndex];
        if (item.type != InlineItemType::TextRun || item.text.empty()) continue;
        runtimeOptions.paragraphTextOffset = itemIndex < bidiContext.itemSpans.size() ? bidiContext.itemSpans[itemIndex].start : 0;
        FontFallbackRuntimeResult runtime = options.textRuntimeProvider
            ? options.textRuntimeProvider(item, runtimeOptions)
            : textRuntime_->shapeParagraph(item, runtimeOptions);
        if (!runtime.ready || (options.requireCommittedShaping &&
                               (runtime.committedShapingTransactionCount == 0 ||
                                runtime.abortedShapingTransactionCount > 0))) {
            runtimeResults.push_back(std::move(runtime));
            result.textRuntimeResults = std::make_shared<const std::vector<FontFallbackRuntimeResult>>(std::move(runtimeResults));
            result.issues.push_back(makeExecutionIssue(ParagraphLayoutTransactionIssueKind::MissingGlyphBuffer,
                                              IssueSeverity::Blocking,
                                              options.requireCommittedShaping ? "paragraph transaction requires committed HarfBuzz shaping for every span"
                                                  : "font fallback runtime did not produce a complete shaped span",
                                              item.sourceRange));
            return snapshot;
        }
        runtimeResults.push_back(std::move(runtime));
    }
    result.textRuntimeResults = std::make_shared<const std::vector<FontFallbackRuntimeResult>>(std::move(runtimeResults));
    result.shapingCommitReady = std::all_of(
        result.textRuntimes().begin(), result.textRuntimes().end(), [](const FontFallbackRuntimeResult& runtime) {
            return runtime.committedShapingTransactionCount > 0 && runtime.abortedShapingTransactionCount == 0;
        });
    result.bidiCommitReady = std::all_of(
        result.textRuntimes().begin(), result.textRuntimes().end(), [](const FontFallbackRuntimeResult& runtime) {
            return runtime.bidiSourceMapReady;
        });
    result.fontFallbackCommitReady = std::all_of(
        result.textRuntimes().begin(), result.textRuntimes().end(), [](const FontFallbackRuntimeResult& runtime) {
            return runtime.fontFallbackCommitReady && runtime.fontIdentityReady;
        });
    if (options.requireCommittedShaping && !result.shapingCommitReady) {
        result.issues.push_back(makeExecutionIssue(ParagraphLayoutTransactionIssueKind::MissingGlyphBuffer, IssueSeverity::Blocking,
            "paragraph publication requires committed shaping for every span", request.sourceRange()));
        return snapshot;
    }
    if (!result.bidiCommitReady) {
        result.issues.push_back(makeExecutionIssue(ParagraphLayoutTransactionIssueKind::MissingOrderingContract,
            IssueSeverity::Blocking,
            "paragraph publication requires a complete logical-to-visual bidi source map", request.sourceRange()));
        return snapshot;
    }
    const DiagnosticTimer layoutTimer;
    result.paragraphFrame = layoutTransactionClusters(result.textRuntimeResults, requestItems, bidiContext, request.maxWidth, request.lineHeight, request.align, request.wrapLines, request.tabWidth,
                                                       options.useUnicodeLineBreaks, options.emergencyBreakLongRuns);
#if defined(DEBUG) && DEBUG
    result.layoutNanoseconds = layoutTimer.elapsedNanoseconds();
#endif
    if (result.paragraphFrame.lines.empty()) {
        result.issues.push_back(makeExecutionIssue(ParagraphLayoutTransactionIssueKind::MissingLineCandidates,
                                          IssueSeverity::Blocking, "paragraph transaction produced no lines",
                                          request.sourceRange()));
        return snapshot;
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (cancelledTransactions_.count(request.transactionId) > 0) {
            result.finalState = ParagraphLayoutTransactionState::Cancelled;
            result.cancelledBeforePublish = true;
            return snapshot;
        }
        if (!providerGenerationIsCurrent(providerGeneration_, request) ||
            !fontGenerationIsCurrent(request, options) || !providerSnapshotIsCurrent(request, options)) {
            result.publicationOutcome = TextPublicationOutcome::Retry;
            result.issues.push_back(makeExecutionIssue(ParagraphLayoutTransactionIssueKind::GenerationMismatch,
                                              IssueSeverity::Blocking,
                                              providerGenerationIsCurrent(providerGeneration_, request) && fontGenerationIsCurrent(request, options)
                                                  ? "paragraph transaction provider snapshot changed before publish"
                                                  : "paragraph transaction font generation changed before publish",
                                              request.sourceRange()));
            return snapshot;
        }
        result.finalState = ParagraphLayoutTransactionState::Completed;
        result.publicationOutcome = TextPublicationOutcome::Committed;
        result.published = true;
        if (cacheableOptions && request.cacheResult) {
            const bool inserted = cache_.find(resolvedCacheKey) == cache_.end();
            // The runtime and cache retain the same immutable result; no deep copy on insertion.
            cache_[resolvedCacheKey] = snapshot;
            if (inserted) cacheOrder_.push_back(resolvedCacheKey);
            while (cache_.size() > maxCachedParagraphs_ && !cacheOrder_.empty()) {
                cache_.erase(cacheOrder_.front());
                cacheOrder_.pop_front();
            }
        }
    }
    return snapshot;
}

void ParagraphLayoutTransactionExecutor::cancel(const std::string& transactionId) {
    std::lock_guard<std::mutex> lock(mutex_);
    cancelledTransactions_.insert(transactionId);
}

void ParagraphLayoutTransactionExecutor::invalidateBeforeGeneration(size_t generation) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto it = cache_.begin(); it != cache_.end();) {
        if (effectiveFontGeneration(it->second->request) < generation) it = cache_.erase(it);
        else ++it;
    }
    cacheOrder_.erase(std::remove_if(cacheOrder_.begin(), cacheOrder_.end(), [this](const std::string& key) { return cache_.find(key) == cache_.end(); }), cacheOrder_.end());
}

void ParagraphLayoutTransactionExecutor::rolloverProviderGeneration(uint64_t generation) {
    if (generation == 0) return;
    std::lock_guard<std::mutex> lock(mutex_);
    if (generation <= providerGeneration_) return;
    providerGeneration_ = generation;
    for (auto it = cache_.begin(); it != cache_.end();) {
        if (effectiveFontGeneration(it->second->request) < generation) it = cache_.erase(it);
        else ++it;
    }
    cacheOrder_.erase(std::remove_if(cacheOrder_.begin(), cacheOrder_.end(), [this](const std::string& key) { return cache_.find(key) == cache_.end(); }), cacheOrder_.end());
}

void ParagraphLayoutTransactionExecutor::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    cache_.clear();
    cacheOrder_.clear();
    cancelledTransactions_.clear();
    providerGeneration_ = 0;
}

size_t ParagraphLayoutTransactionExecutor::cachedParagraphCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return cache_.size();
}

}
