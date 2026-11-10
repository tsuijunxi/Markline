//
//  ParagraphLayoutTransactionExecutor.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ParagraphLayoutTransaction.h"

#include <algorithm>
#include "DiagnosticTimer.h"
#include <cmath>
#include <iomanip>
#include <iterator>
#include <limits>
#include <locale>
#include <set>
#include <sstream>

namespace md {

namespace {

std::string directOptionsCacheKey(const ParagraphLayoutTransactionExecutionOptions& options) {
    // Opaque callbacks can be replaced or change captured state in place.
    if (options.textRuntimeProvider || options.currentFontGeneration) return {};
    const auto& runtime = options.textRuntimeOptions;
    const auto& shaping = runtime.shaperOptions;
    const auto& snapshot = options.providerSnapshot;
    std::ostringstream key;
    key.imbue(std::locale::classic());
    key << std::hexfloat << "direct|" << options.requireCurrentProviderSnapshot << ':' << options.useUnicodeLineBreaks
        << ':' << options.emergencyBreakLongRuns << ':' << options.requireCommittedShaping;
    const auto appendFont = [&key](const FontFallbackCandidate& font) {
        key << '|' << std::quoted(font.familyName) << ':' << font.fontStyle << ':' << font.fontSize << ':' << static_cast<int>(font.role);
    };
    appendFont(runtime.fallbackOptions.primaryFont);
    appendFont(runtime.fallbackOptions.fallbackFont);
    appendFont(runtime.fallbackOptions.emojiFont);
    key << '|' << std::quoted(shaping.fontName) << ':' << shaping.fontStyle << ':' << shaping.fontSize
        << ':' << std::quoted(shaping.language) << ':' << static_cast<int>(shaping.direction)
        << '|' << shaping.features.size();
    for (const auto& feature : shaping.features) {
        key << '|' << std::quoted(feature.tag) << ':' << feature.enabled << ':' << feature.start << ':' << feature.end;
    }
    key << '|' << static_cast<bool>(shaping.horizontalAdvances);
    if (shaping.horizontalAdvances) {
        key << ':' << shaping.horizontalAdvances->size();
        for (double advance : *shaping.horizontalAdvances) key << ':' << advance;
    }
    // paragraphBidi and paragraphTextOffset are replaced from the request below.
    key << '|' << static_cast<int>(runtime.platform) << ':' << runtime.allowFallbackShaper << ':' << runtime.requireRealShaping
        << ':' << runtime.fontGeneration << ':' << runtime.maxBlobCacheEntries << ':' << runtime.maxCoverageCacheEntries
        << ':' << runtime.maxShapingCacheEntries << ':' << runtime.maxFallbackPlanCacheEntries
        << ':' << runtime.maxBlobCacheBytes << ':' << runtime.maxCoverageCacheBytes
        << ':' << runtime.maxShapingCacheBytes << ':' << runtime.maxFallbackPlanCacheBytes;
    key << '|' << static_cast<int>(snapshot.platform) << ':' << std::quoted(snapshot.fontProvider)
        << ':' << std::quoted(snapshot.shapingProvider) << ':' << std::quoted(snapshot.shapingVersion)
        << ':' << std::quoted(snapshot.bidiProvider) << ':' << std::quoted(snapshot.bidiVersion)
        << ':' << std::quoted(snapshot.fontEnvironmentId) << ':' << std::quoted(snapshot.deviceIdentity)
        << ':' << std::quoted(snapshot.fontCatalogFingerprint) << ':' << snapshot.fontCatalogSnapshotGeneration
        << ':' << std::quoted(snapshot.fontCatalogSnapshotDigest) << ':' << std::quoted(snapshot.captureSource)
        << ':' << snapshot.capturedAtRuntime;
    return key.str();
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
    InlineItem item;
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

std::string bidiTextForItem(const InlineItem& item) {
    switch (item.type) {
        case InlineItemType::TextRun:
            return item.text;
        case InlineItemType::Glue:
            return item.text.empty() ? std::string(" ") : item.text;
        case InlineItemType::SoftBreak:
            return "\n";
        case InlineItemType::HardBreak:
            return item.text.empty() ? std::string("\n") : item.text;
        case InlineItemType::InlineImage:
        case InlineItemType::InlineCustomView:
            return "\xEF\xBF\xBC";
        case InlineItemType::Penalty:
            return {};
    }
    return {};
}

ParagraphBidiContext makeParagraphBidiContext(const std::vector<InlineItem>& items) {
    ParagraphBidiContext context;
    context.itemSpans.reserve(items.size());
    for (const InlineItem& item : items) {
        ParagraphTextSpan span;
        span.start = context.text.size();
        context.text += bidiTextForItem(item);
        span.end = context.text.size();
        context.itemSpans.push_back(span);
    }
    if (!context.text.empty()) {
        FriBidiResolver resolver;
        context.bidi = resolver.prepare(context.text);
    }
    return context;
}

void reorderUnitsByLevels(std::vector<TransactionClusterUnit>& units) {
    if (units.empty()) return;
    unsigned int maximum = 0;
    unsigned int lowestOdd = 255;
    for (const auto& unit : units) {
        maximum = std::max(maximum, unit.level);
        if ((unit.level & 1u) != 0u) lowestOdd = std::min(lowestOdd, unit.level);
    }
    if (lowestOdd == 255) return;
    for (unsigned int level = maximum; level >= lowestOdd; --level) {
        size_t start = 0;
        while (start < units.size()) {
            while (start < units.size() && units[start].level < level) ++start;
            size_t end = start;
            while (end < units.size() && units[end].level >= level) ++end;
            if (end > start) std::reverse(units.begin() + start, units.begin() + end);
            start = end;
        }
        if (level == 0) break;
    }
}

void reorderUnitsVisually(std::vector<TransactionClusterUnit>& units, const ParagraphBidiContext& context) {
    if (units.empty()) return;
    size_t textStart = context.text.size();
    size_t textEnd = 0;
    for (const auto& unit : units) {
        if (unit.paragraphTextEnd <= unit.paragraphTextStart) continue;
        textStart = std::min(textStart, unit.paragraphTextStart);
        textEnd = std::max(textEnd, unit.paragraphTextEnd);
    }
    std::vector<size_t> visualOffsets;
    if (textStart >= textEnd || !context.bidi.reorderLine(textStart, textEnd, visualOffsets)) {
        reorderUnitsByLevels(units);
        return;
    }
    std::vector<std::pair<size_t, size_t>> ranks;
    ranks.reserve(visualOffsets.size());
    for (size_t index = 0; index < visualOffsets.size(); ++index) ranks.emplace_back(visualOffsets[index], index);
    std::sort(ranks.begin(), ranks.end());
    for (auto& unit : units) {
        unit.visualOrder = std::numeric_limits<size_t>::max();
        auto position = std::lower_bound(ranks.begin(), ranks.end(), std::make_pair(unit.paragraphTextStart, size_t{0}));
        for (; position != ranks.end() && position->first < unit.paragraphTextEnd; ++position) unit.visualOrder = std::min(unit.visualOrder, position->second);
    }
    std::stable_sort(units.begin(), units.end(), [&](const auto& left, const auto& right) {
        return left.visualOrder < right.visualOrder;
    });
}

double unitAdvance(const TransactionClusterUnit& unit) {
    if (unit.item.shapedText) return std::max(0.0, unit.item.shapedText->advanceX);
    return std::max(0.0, unit.item.width);
}

void resolveTabAdvance(TransactionClusterUnit& unit, double x, double tabWidth) {
    if (tabWidth > 0.0 && unit.item.type == InlineItemType::Glue && unit.item.text == "\t") {
        const double remainder = std::fmod(std::max(0.0, x), tabWidth);
        unit.item.width = tabWidth - remainder;
    }
}

double lineUnitsWidth(std::vector<TransactionClusterUnit>& units, double tabWidth) {
    double width = 0.0;
    for (size_t i = 0; i < units.size(); ++i) {
        const bool code = units[i].item.style.code;
        const bool previousCode = i > 0 && units[i - 1].item.style.code;
        const bool nextCode = i + 1 < units.size() && units[i + 1].item.style.code;
        if (code && !previousCode) {
            width += kInlineCodeOuterSpacing + kInlineCodeHorizontalPadding;
        }
        resolveTabAdvance(units[i], width, tabWidth);
        width += unitAdvance(units[i]);
        if (code && !nextCode) {
            width += kInlineCodeHorizontalPadding + kInlineCodeOuterSpacing;
        }
    }
    return width;
}

void updateLineBreakState(std::vector<TransactionClusterUnit>& units, double& width, size_t& lastBreakCount, double tabWidth) {
    width = lineUnitsWidth(units, tabWidth);
    lastBreakCount = 0;
    for (size_t i = 0; i < units.size(); ++i) {
        if (units[i].allowBreakAfter) lastBreakCount = i + 1;
    }
}

TextVerticalMetrics unitVerticalMetrics(const TransactionClusterUnit& unit, double lineHeight) {
    if (unit.item.isAttachment()) {
        TextVerticalMetrics metrics;
        metrics.ascent = unit.item.height;
        metrics.descent = unit.item.depth;
        metrics.lineHeight = metrics.ascent + metrics.descent;
        metrics.baseline = metrics.ascent;
        metrics.source = VerticalMetricsSource::Custom;
        return metrics;
    }
    const double requestedHeight = lineHeight * unit.item.style.fontScale();
    if (unit.item.shapedText && unit.item.shapedText->verticalMetrics.isValid()) {
        return VerticalMetricsResolver::normalize(unit.item.shapedText->verticalMetrics, requestedHeight);
    }
    return VerticalMetricsResolver::fallback(requestedHeight);
}

void appendTransactionLine(ParagraphFrame& paragraph, std::vector<TransactionClusterUnit>&& units, double lineHeight, double maxWidth, Align align, const ParagraphBidiContext& context) {
    if (units.empty()) return;
    reorderUnitsVisually(units, context);
    LineFrame line;
    line.y = paragraph.height;
    double ascent = 0.0, descent = 0.0;
    VerticalMetricsSource source = VerticalMetricsSource::Fallback;
    for (const auto& unit : units) {
        if (unit.item.type != InlineItemType::TextRun && !unit.item.isAttachment()) continue;
        const auto metrics = unitVerticalMetrics(unit, lineHeight);
        const double shift = unit.item.style.baselineOffset(lineHeight);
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
    for (size_t i = 0; i < units.size(); ++i) {
        const auto& unit = units[i];
        const bool code = unit.item.style.code;
        const bool leadingCodePadding = code && (i == 0 || !units[i - 1].item.style.code);
        const bool trailingCodePadding = code && (i + 1 == units.size() || !units[i + 1].item.style.code);
        InlineFrame frame;
        frame.item = unit.item;
        frame.runtimeIndex = unit.runtimeIndex;
        frame.runIndex = unit.runIndex;
        frame.decodedTextOffset = unit.paragraphTextStart;
        if (unit.item.shapedText) frame.shapedText = *unit.item.shapedText;
        frame.inlineCodeLeadingPadding = leadingCodePadding;
        frame.inlineCodeTrailingPadding = trailingCodePadding;
        frame.x = x + (leadingCodePadding ? kInlineCodeOuterSpacing + kInlineCodeHorizontalPadding : 0.0);
        frame.verticalMetrics = unitVerticalMetrics(unit, lineHeight);
        frame.baseline = line.y + line.baseline + unit.item.style.baselineOffset(lineHeight);
        frame.y = frame.baseline - frame.verticalMetrics.baseline;
        frame.width = unitAdvance(unit) + (leadingCodePadding ? kInlineCodeOuterSpacing + kInlineCodeHorizontalPadding : 0.0) +
            (trailingCodePadding ? kInlineCodeHorizontalPadding + kInlineCodeOuterSpacing : 0.0);
        frame.height = unit.item.isAttachment() ? unit.item.height : frame.verticalMetrics.lineHeight;
        frame.depth = unit.item.isAttachment() ? unit.item.depth : 0.0;
        frame.sourceRange = unit.item.sourceRange;
        x += frame.width;
        line.children.push_back(std::move(frame));
    }
    line.width = x;
    const double remaining = std::max(0.0, maxWidth - line.width);
    double offset = 0.0;
    if (align == Align::Center) offset = remaining * 0.5;
    else if (align == Align::Right || (align == Align::Natural && context.bidi.paragraph.baseDirection == TextDirection::RightToLeft)) offset = remaining;
    if (offset > 0.0) for (InlineFrame& child : line.children) child.x += offset;
    paragraph.width = std::max(paragraph.width, line.width);
    paragraph.height += line.height;
    paragraph.lines.push_back(std::move(line));
}

std::string stablePublicationDigest(const ParagraphLayoutTransactionResult& result) {
    std::ostringstream canonical;
    canonical << "v1|provider-receipt=" << result.request.providerReceiptDigest << "|decision=" << (result.publicationDecisionReady ? 1 : 0)
              << "|shaping=" << (result.shapingCommitReady ? 1 : 0) << "|bidi=" << (result.bidiCommitReady ? 1 : 0)
              << "|font=" << (result.fontFallbackCommitReady ? 1 : 0);
    for (const auto& runtime : result.textRuntimeResults) {
        canonical << "|runtime=" << runtime.item.sourceRange.start << ':' << runtime.item.sourceRange.end;
        for (const auto& run : runtime.runs) {
            canonical << "|run=" << run.sourceRange.start << ':' << run.sourceRange.end
                      << ':' << run.stableFontId << ':' << run.embeddingLevel
                      << ':' << static_cast<int>(run.direction);
            for (const auto& glyph : run.shaping.shapedRun.glyphs) {
                canonical << ':' << glyph.glyphId << ':' << std::fixed << std::setprecision(4) << glyph.xAdvance << ':' << glyph.yAdvance << ':'
                          << glyph.xOffset << ':' << glyph.yOffset;
            }
        }
    }
    for (const auto& line : result.paragraphFrame.lines) {
        canonical << "|line=" << std::fixed << std::setprecision(4) << line.y << ':' << line.width << ':' << line.height << ':' << line.baseline;
        for (const auto& child : line.children) {
            canonical << "|child=" << child.sourceRange.start << ':' << child.sourceRange.end << ':' << child.x << ':' << child.width;
        }
    }
    uint64_t hash = 1469598103934665603ull;
    for (unsigned char byte : canonical.str()) {
        hash ^= byte;
        hash *= 1099511628211ull;
    }
    std::ostringstream digest;
    digest << "ptx-v1-" << std::hex << hash;
    return digest.str();
}

ParagraphFrame layoutTransactionClusters(const std::vector<FontFallbackRuntimeResult>& runtimes, const std::vector<InlineItem>& requestItems, const ParagraphBidiContext& bidiContext, double maxWidth, double lineHeight, Align align, bool wrapLines, double tabWidth, bool useUnicodeLineBreaks, bool emergencyBreakLongRuns, std::vector<InlineItem>& retainedItems) {
    ParagraphFrame paragraph;
    paragraph.bidiParagraph = bidiContext.bidi.paragraph;

    std::vector<TransactionClusterUnit> logicalUnits;
    size_t runtimeIndex = 0;
    size_t sequentialOffset = 0;
    for (size_t itemIndex = 0; itemIndex < requestItems.size(); ++itemIndex) {
        const InlineItem& sourceItem = requestItems[itemIndex];
        const ParagraphTextSpan itemSpan = itemIndex < bidiContext.itemSpans.size() ? bidiContext.itemSpans[itemIndex] : ParagraphTextSpan();
        if (sourceItem.type != InlineItemType::TextRun || sourceItem.text.empty()) {
            if (sourceItem.type == InlineItemType::Penalty) continue;
            TransactionClusterUnit unit;
            unit.item = sourceItem;
            unit.logicalStart = sourceItem.sourceRange.isValid() ? static_cast<size_t>(sourceItem.sourceRange.start) : sequentialOffset;
            unit.logicalEnd = sourceItem.sourceRange.isValid() ? static_cast<size_t>(sourceItem.sourceRange.end) : sequentialOffset + 1;
            unit.allowBreakAfter = sourceItem.isAttachment() || sourceItem.type == InlineItemType::SoftBreak || sourceItem.type == InlineItemType::Glue;
            // Match Markline's existing SpecNode rendering semantics: source line
            // breaks remain visible instead of becoming zero-width joins.
            unit.mustBreakAfter = sourceItem.type == InlineItemType::HardBreak || sourceItem.type == InlineItemType::SoftBreak;
            unit.paragraphTextStart = itemSpan.start;
            unit.paragraphTextEnd = itemSpan.end;
            sequentialOffset = unit.logicalEnd;
            logicalUnits.push_back(std::move(unit));
            continue;
        }
        if (runtimeIndex >= runtimes.size()) break;
        const size_t currentRuntimeIndex = runtimeIndex++;
        const auto& runtime = runtimes[currentRuntimeIndex];
        std::set<size_t> allowedBreaks;
        std::set<size_t> requiredBreaks;
        if (wrapLines && useUnicodeLineBreaks) {
            for (const auto& opportunity : LineBreakResolver::collectClusterSafe(runtime.item.text)) {
                if (opportunity.strength == BreakStrength::Allow) allowedBreaks.insert(opportunity.offset);
                if (opportunity.strength == BreakStrength::Must) requiredBreaks.insert(opportunity.offset);
            }
        }
        for (size_t runIndex = 0; runIndex < runtime.runs.size(); ++runIndex) {
            const auto& run = runtime.runs[runIndex];
            InlineItem shapedItem = sourceItem.sliceText(run.textStart, run.textEnd);
            size_t clusterIndex = 0;
            for (InlineItem& clusterItem : run.shaping.shapedRun.splitInlineItem(shapedItem)) {
                const auto& clusters = run.shaping.shapedRun.clusters;
                while (clusterIndex < clusters.size() &&
                    (clusters[clusterIndex].textStart >= shapedItem.text.size() ||
                     clusters[clusterIndex].textEnd <= clusters[clusterIndex].textStart)) ++clusterIndex;
                const size_t localStart = clusterIndex < clusters.size()
                    ? run.textStart + clusters[clusterIndex].textStart : run.textStart;
                const size_t localEnd = clusterIndex < clusters.size()
                    ? run.textStart + std::min(clusters[clusterIndex].textEnd, shapedItem.text.size()) : run.textEnd;
                if (clusterIndex < clusters.size()) ++clusterIndex;
                TransactionClusterUnit unit;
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
                unit.allowBreakAfter = allowedBreaks.count(localEnd) > 0;
                unit.mustBreakAfter = requiredBreaks.count(localEnd) > 0 || clusterItem.text == "\n";
                unit.item = std::move(clusterItem);
                logicalUnits.push_back(std::move(unit));
            }
        }
        sequentialOffset += sourceItem.text.size();
    }
    std::stable_sort(logicalUnits.begin(), logicalUnits.end(), [](const TransactionClusterUnit& a, const TransactionClusterUnit& b) {
        if (a.logicalStart != b.logicalStart) return a.logicalStart < b.logicalStart;
        return a.logicalEnd < b.logicalEnd;
    });

    std::vector<TransactionClusterUnit> lineUnits;
    double lineWidth = 0.0;
    size_t lastBreakCount = 0;
    for (auto& unit : logicalUnits) {
        if (unit.item.text == "\n") {
            appendTransactionLine(paragraph, std::move(lineUnits), lineHeight, maxWidth, align, bidiContext);
            lineUnits.clear();
            lineWidth = 0.0;
            lastBreakCount = 0;
            continue;
        }
        resolveTabAdvance(unit, lineWidth, tabWidth);
        const size_t previousBreakCount = lastBreakCount;
        const bool beginsCode = unit.item.style.code && (lineUnits.empty() || !lineUnits.back().item.style.code);
        lineWidth += unitAdvance(unit) + (beginsCode ? 2.0 * (kInlineCodeOuterSpacing + kInlineCodeHorizontalPadding) : 0.0);
        lineUnits.push_back(unit);
        if (unit.allowBreakAfter) lastBreakCount = lineUnits.size();
        if (wrapLines && lineUnits.size() > 1 && lineWidth > maxWidth) {
            const size_t breakCount = lastBreakCount < lineUnits.size() ? lastBreakCount : previousBreakCount;
            if (breakCount > 0) {
                std::vector<TransactionClusterUnit> prefix(std::make_move_iterator(lineUnits.begin()), std::make_move_iterator(lineUnits.begin() + breakCount));
                appendTransactionLine(paragraph, std::move(prefix), lineHeight, maxWidth, align, bidiContext);
                lineUnits.erase(lineUnits.begin(), lineUnits.begin() + breakCount);
                updateLineBreakState(lineUnits, lineWidth, lastBreakCount, tabWidth);
            } else if (emergencyBreakLongRuns) {
                lineUnits.pop_back();
                appendTransactionLine(paragraph, std::move(lineUnits), lineHeight, maxWidth, align, bidiContext);
                lineUnits.clear();
                lineUnits.push_back(unit);
                updateLineBreakState(lineUnits, lineWidth, lastBreakCount, tabWidth);
            }
        }
        retainedItems.push_back(unit.item);
        if (unit.mustBreakAfter) {
            appendTransactionLine(paragraph, std::move(lineUnits), lineHeight, maxWidth, align, bidiContext);
            lineUnits.clear();
            lineWidth = 0.0;
            lastBreakCount = 0;
        }
    }
    appendTransactionLine(paragraph, std::move(lineUnits), lineHeight, maxWidth, align, bidiContext);
    if (paragraph.lines.empty()) {
        appendTransactionLine(paragraph, std::move(logicalUnits), lineHeight, maxWidth, align, bidiContext);
    }
    return paragraph;
}

}

bool ParagraphLayoutTransactionResult::ready() const {
    const bool hasText = std::any_of(request.items.begin(), request.items.end(), [](const InlineItem& item) { return item.type == InlineItemType::TextRun && !item.text.empty(); });
    const bool runtimeReady = executionRequestHasContent(request) && (!hasText || !textRuntimeResults.empty()) &&
        std::all_of(textRuntimeResults.begin(), textRuntimeResults.end(), [](const FontFallbackRuntimeResult& runtime) { return runtime.ready; });
    return published && !cancelledBeforePublish && finalState != ParagraphLayoutTransactionState::Cancelled &&
           runtimeReady && !paragraphFrame.lines.empty() && issues.empty();
}

ParagraphLayoutTransactionExecutor::ParagraphLayoutTransactionExecutor(std::shared_ptr<FontFallbackRuntime> textRuntime) : textRuntime_(textRuntime) {}

ParagraphLayoutTransactionResult ParagraphLayoutTransactionExecutor::execute(const ParagraphLayoutTransactionRequest& request, const ParagraphLayoutTransactionExecutionOptions& options) {
    return executeWithCacheKey(request, options, directOptionsCacheKey(options));
}

ParagraphLayoutTransactionResult ParagraphLayoutTransactionExecutor::executeInCacheNamespace(const ParagraphLayoutTransactionRequest& request,
    const ParagraphLayoutTransactionExecutionOptions& options, uint64_t cacheNamespace) {
    return executeWithCacheKey(request, options, "runtime|" + std::to_string(cacheNamespace));
}

ParagraphLayoutTransactionResult ParagraphLayoutTransactionExecutor::executeWithCacheKey(const ParagraphLayoutTransactionRequest& request,
    const ParagraphLayoutTransactionExecutionOptions& options, const std::string& optionsCacheKey) {
    ParagraphLayoutTransactionResult result;
    result.request = request;
    result.providerRolloverReceipt = options.providerRolloverReceipt;
    result.finalState = ParagraphLayoutTransactionState::Running;
    const bool cacheableOptions = !optionsCacheKey.empty();
    const std::string resolvedCacheKey = optionsCacheKey + '|' + request.cacheIdentity();

    if (!textRuntime_ && !options.textRuntimeProvider) {
        result.issues.push_back(makeExecutionIssue(ParagraphLayoutTransactionIssueKind::MissingGlyphBuffer, IssueSeverity::Blocking,
                                          "paragraph transaction has no font fallback runtime", request.sourceRange()));
        return result;
    }
    if (!executionRequestHasContent(request) || !executionRequestDimensionsReady(request) || request.transactionId.empty() || request.generation == 0) {
        result.issues.push_back(makeExecutionIssue(ParagraphLayoutTransactionIssueKind::MissingTextRun, IssueSeverity::Blocking,
                                          "paragraph transaction request is incomplete", request.sourceRange()));
        return result;
    }
    if (!fontGenerationIsCurrent(request, options) || !providerSnapshotIsCurrent(request, options)) {
        result.publicationOutcome = TextPublicationOutcome::Retry;
        result.issues.push_back(makeExecutionIssue(ParagraphLayoutTransactionIssueKind::GenerationMismatch, IssueSeverity::Blocking,
                                          providerSnapshotIsCurrent(request, options)
                                              ? "paragraph transaction font generation is stale before execution"
                                              : "paragraph transaction provider snapshot is stale before execution",
                                          request.sourceRange()));
        return result;
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (request.state == ParagraphLayoutTransactionState::Cancelled || cancelledTransactions_.count(request.transactionId) > 0) {
            result.finalState = ParagraphLayoutTransactionState::Cancelled;
            result.cancelledBeforePublish = true;
            return result;
        }
        const auto cached = cache_.find(resolvedCacheKey);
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
                return result;
            }
            result = cached->second;
            result.request = request;
            result.providerRolloverReceipt = options.providerRolloverReceipt;
            result.finalState = ParagraphLayoutTransactionState::Reused;
            result.cacheHit = true;
            return result;
        }
    }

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
            result.textRuntimeResults.push_back(std::move(runtime));
            result.issues.push_back(makeExecutionIssue(ParagraphLayoutTransactionIssueKind::MissingGlyphBuffer,
                                              IssueSeverity::Blocking,
                                              options.requireCommittedShaping ? "paragraph transaction requires committed HarfBuzz shaping for every span"
                                                  : "font fallback runtime did not produce a complete shaped span",
                                              item.sourceRange));
            return result;
        }
        result.textRuntimeResults.push_back(std::move(runtime));
    }
    result.shapingCommitReady = std::all_of(
        result.textRuntimeResults.begin(), result.textRuntimeResults.end(), [](const FontFallbackRuntimeResult& runtime) {
            return runtime.committedShapingTransactionCount > 0 && runtime.abortedShapingTransactionCount == 0;
        });
    result.bidiCommitReady = std::all_of(
        result.textRuntimeResults.begin(), result.textRuntimeResults.end(), [](const FontFallbackRuntimeResult& runtime) {
            return runtime.bidiSourceMapReady;
        });
    result.fontFallbackCommitReady = std::all_of(
        result.textRuntimeResults.begin(), result.textRuntimeResults.end(), [](const FontFallbackRuntimeResult& runtime) {
            return runtime.fontFallbackCommitReady && runtime.fontIdentityReady;
        });
    result.publicationDecisionReady = result.shapingCommitReady && result.bidiCommitReady && result.fontFallbackCommitReady;
    if (options.requireCommittedShaping && !result.shapingCommitReady) {
        result.issues.push_back(makeExecutionIssue(ParagraphLayoutTransactionIssueKind::MissingGlyphBuffer, IssueSeverity::Blocking,
            "paragraph publication requires committed shaping for every span", request.sourceRange()));
        return result;
    }
    if (!result.bidiCommitReady) {
        result.issues.push_back(makeExecutionIssue(ParagraphLayoutTransactionIssueKind::MissingOrderingContract,
            IssueSeverity::Blocking,
            "paragraph publication requires a complete logical-to-visual bidi source map", request.sourceRange()));
        return result;
    }
    const DiagnosticTimer layoutTimer;
    result.paragraphFrame = layoutTransactionClusters(result.textRuntimeResults, requestItems, bidiContext, request.maxWidth, request.lineHeight, request.align, request.wrapLines, request.tabWidth,
                                                       options.useUnicodeLineBreaks, options.emergencyBreakLongRuns, result.retainedLayoutItems);
    result.layoutNanoseconds = layoutTimer.elapsedNanoseconds();
    result.publicationDigest = stablePublicationDigest(result);
    result.publicationDigestReady = result.publicationDecisionReady && !result.publicationDigest.empty();
    if (result.paragraphFrame.lines.empty()) {
        result.issues.push_back(makeExecutionIssue(ParagraphLayoutTransactionIssueKind::MissingLineCandidates,
                                          IssueSeverity::Blocking, "paragraph transaction produced no lines",
                                          request.sourceRange()));
        return result;
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (cancelledTransactions_.count(request.transactionId) > 0) {
            result.finalState = ParagraphLayoutTransactionState::Cancelled;
            result.cancelledBeforePublish = true;
            return result;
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
            return result;
        }
        result.finalState = ParagraphLayoutTransactionState::Completed;
        result.publicationOutcome = TextPublicationOutcome::Committed;
        result.published = true;
        if (cacheableOptions && request.cacheResult) {
            const bool inserted = cache_.find(resolvedCacheKey) == cache_.end();
            cache_[resolvedCacheKey] = result;
            if (inserted) cacheOrder_.push_back(resolvedCacheKey);
            while (cache_.size() > maxCachedParagraphs_ && !cacheOrder_.empty()) {
                cache_.erase(cacheOrder_.front());
                cacheOrder_.pop_front();
            }
        }
    }
    return result;
}

void ParagraphLayoutTransactionExecutor::cancel(const std::string& transactionId) {
    std::lock_guard<std::mutex> lock(mutex_);
    cancelledTransactions_.insert(transactionId);
}

void ParagraphLayoutTransactionExecutor::invalidateBeforeGeneration(size_t generation) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto it = cache_.begin(); it != cache_.end();) {
        if (effectiveFontGeneration(it->second.request) < generation) it = cache_.erase(it);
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
        if (effectiveFontGeneration(it->second.request) < generation) it = cache_.erase(it);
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
