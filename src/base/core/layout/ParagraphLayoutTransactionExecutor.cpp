//
//  ParagraphLayoutTransactionExecutor.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ParagraphLayoutTransaction.h"
#include "CacheKeyFormatting.h"
#include "utf8proc.h"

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
    bool simpleTextRun = false;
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

// Deliberately narrow: printable ASCII, Han, full-width ASCII and common
// punctuation. Marks, selectors, joining controls and invalid UTF-8 all miss.
bool simpleMixedText(const std::string& text, size_t start = 0) {
    const auto* bytes = reinterpret_cast<const utf8proc_uint8_t*>(text.data());
    for (size_t i = start; i < text.size();) {
        if (bytes[i] >= 32 && bytes[i] <= 126) { ++i; continue; }
        utf8proc_int32_t cp = 0;
        const auto n = utf8proc_iterate(bytes + i, static_cast<utf8proc_ssize_t>(text.size() - i), &cp);
        if (n <= 0) return false;
        if (!((cp >= 0x3400 && cp <= 0x4DBF) || (cp >= 0x4E00 && cp <= 0x9FFF) ||
              (cp >= 0x3000 && cp <= 0x301F) || (cp >= 0xFF01 && cp <= 0xFF5E) ||
              cp == 0x00B7 || cp == 0x2013 || cp == 0x2014 || cp == 0x2018 || cp == 0x2019 ||
              cp == 0x201C || cp == 0x201D || cp == 0x2026)) return false;
        i += static_cast<size_t>(n);
    }
    return true;
}

ParagraphBidiContext makeParagraphBidiContext(const std::vector<InlineItem>& items,
                                                const ParagraphLayoutTransactionResult* prior = nullptr,
                                                bool allowSimple = false) {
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
    // This alphabet contains only L, ASCII numbers and neutral characters.
    // Without RTL, Arabic numbers or directional controls, all levels are 0.
    // Validate the suffix only after an exact byte match on a complete UTF-8 prefix.
    if (allowSimple && items.size() == 1 && items.front().type == InlineItemType::TextRun && !context.text.empty()) {
        size_t start = 0;
        if (prior && prior->simpleTextRun && prior->request.items.size() == 1) {
            const auto& old = prior->request.items.front().text;
            if (context.text.compare(0, old.size(), old) == 0) start = old.size();
        }
        context.simpleTextRun = simpleMixedText(context.text, start);
        if (context.simpleTextRun) {
            BidiRun run;
            run.textEnd = context.text.size();
            context.bidi.paragraph.logicalRuns.push_back(run);
            context.bidi.paragraph.visualRuns.push_back(run);
            return context;
        }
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

// Even a single growing run may reshape at the edit. Keep fresh cluster
// boundaries and line breaks, then reuse only verified frame geometry.
// Moving the new item preserves updated source IDs, glyphs and metadata.
bool reuseWrappedLine(ParagraphFrame& paragraph, const ParagraphFrame& before,
                      const std::vector<TransactionClusterUnit*>& units, size_t count, double trailingWidth) {
    if (paragraph.lines.size() >= before.lines.size()) return false;
    const auto& old = before.lines[paragraph.lines.size()];
    if (old.children.size() != count || old.y != paragraph.height || old.hangingEnd != trailingWidth) return false;
    for (size_t i = 0; i < count; ++i) {
        const auto& prior = old.children[i];
        const auto& next = *units[i];
        if (!next.item.isClusterSlice() || !prior.item.isClusterSlice() || !next.item.shapedText ||
            !prior.item.shapedText || next.item.width != prior.item.width ||
            next.level != kBidiLevelLTR || !(next.item.semantics().style == prior.item.semantics().style) ||
            next.paragraphTextStart != prior.decodedTextOffset) return false;
        const auto& a = next.item.shapedText->verticalMetrics;
        const auto& b = prior.item.shapedText->verticalMetrics;
        if (a.ascent != b.ascent || a.descent != b.descent || a.leading != b.leading || a.lineGap != b.lineGap ||
            a.baseline != b.baseline || a.lineHeight != b.lineHeight || a.source != b.source) return false;
    }
    paragraph.lines.push_back(old);
    auto& line = paragraph.lines.back();
    auto& children = line.children.edit();
    for (size_t i = 0; i < count; ++i) {
        auto& frame = children[i];
        frame.allowBreakAfter = units[i]->allowBreakAfter;
        frame.mustBreakAfter = units[i]->mustBreakAfter;
        frame.item = std::move(units[i]->item);
        frame.runtimeIndex = units[i]->runtimeIndex;
        frame.runIndex = units[i]->runIndex;
    }
    paragraph.height += line.height;
    paragraph.width = std::max(paragraph.width, line.width - trailingWidth);
    return true;
}

void appendTransactionLine(ParagraphFrame& paragraph, std::vector<TransactionClusterUnit*>&& units, double lineHeight, double maxWidth, Align align, const ParagraphBidiContext& context, bool wrapLines, const ParagraphFrame* wrapped, size_t count = std::numeric_limits<size_t>::max()) {
    count = std::min(count, units.size());
    if (count == 0) return;
    double trailingSpaceWidth = 0.0;
    if (context.bidi.paragraph.baseDirection != TextDirection::RightToLeft) {
        for (size_t i = count; i > 0 && isBreakableSpace(*units[i - 1]); --i) trailingSpaceWidth += unitAdvance(*units[i - 1]);
    }
    // The resume path validated both bidi maps. A provider can still
    // return elevated levels, so check the actual units before skipping.
    if (!wrapped || std::any_of(units.begin(), units.begin() + count,
                                [](const auto* unit) { return unit->level != kBidiLevelLTR; }))
        reorderUnitsVisually(units, count, context);
    const size_t lookahead = count < units.size() ? units.back()->paragraphTextEnd : 0;
    if (wrapped && reuseWrappedLine(paragraph, *wrapped, units, count, trailingSpaceWidth)) {
        paragraph.lines.back().wrapLookaheadEnd = lookahead;
        return;
    }
    LineFrame line;
    line.wrapLookaheadEnd = lookahead;
    auto& children = line.children.edit();
    children.reserve(count);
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
        children.emplace_back();
        auto& frame = children.back();
        frame.runtimeIndex = unit.runtimeIndex;
        frame.runIndex = unit.runIndex;
        frame.decodedTextOffset = unit.paragraphTextStart;
        frame.allowBreakAfter = unit.allowBreakAfter;
        frame.mustBreakAfter = unit.mustBreakAfter;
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
    line.hangingEnd = trailingSpaceWidth;
    // Trailing spaces retain source/selection geometry but do not move visible text away from its flush edge.
    const double remaining = std::max(0.0, maxWidth - (line.width - trailingSpaceWidth));
    double offset = 0.0;
    if (align == Align::Center) offset = remaining * 0.5;
    else if (align == Align::Right || (align == Align::Natural && context.bidi.paragraph.baseDirection == TextDirection::RightToLeft)) offset = remaining;
    if (offset > 0.0) for (InlineFrame& child : children) child.x += offset;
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

bool simpleLTR(const BidiParagraph& paragraph) {
    if (paragraph.baseDirection != TextDirection::LeftToRight || paragraph.logicalRuns.empty() ||
        paragraph.logicalRuns.size() != paragraph.visualRuns.size()) return false;
    size_t end = 0;
    for (size_t i = 0; i < paragraph.logicalRuns.size(); ++i) {
        const auto& a = paragraph.logicalRuns[i];
        const auto& b = paragraph.visualRuns[i];
        if (a.direction != TextDirection::LeftToRight || a.level != kBidiLevelLTR ||
            a.textStart != end || a.textEnd <= end || b.textStart != a.textStart || b.textEnd != a.textEnd ||
            b.direction != a.direction || b.level != a.level) return false;
        end = a.textEnd;
    }
    return true;
}

struct ParagraphResume {
    const ParagraphLayoutTransactionResult* prior = nullptr;
    // Start at the last verified mandatory break, then extend across soft wraps.
    size_t items = 0;
    size_t runtimes = 0;
    size_t lines = 0;
    // Stop sharing at the first reshaped run, even if its leading
    // clusters compare equal. Otherwise a long single-script append
    // could retain a different full shaping buffer for every old line.
    size_t shareLimit = std::numeric_limits<size_t>::max();
    size_t copiedBytes = 0;
    size_t shapedItems = 0;
    size_t shapedRuntimes = 0;
    const FontFallbackRuntimeResult* growing = nullptr;
    const ParagraphFrame* wrapped = nullptr;
};

ParagraphResume resumeParagraph(const ParagraphLayoutTransactionRequest& request,
                                const ParagraphLayoutTransactionExecutionOptions& options,
                                const ParagraphBidiContext& context,
                                const ParagraphLayoutTransactionResult* prior, bool simpleTextRun) {
    if (!prior || prior->inlineFramesReleased ||
        request.allowCacheReuse || request.cacheResult || !request.wrapLines ||
        !prior->ready() || prior->paragraphFrame.lines.size() < 2) return {};
    const auto& old = prior->request;
    if (request.fontFamily != old.fontFamily || request.fontStyle != old.fontStyle || request.fontSize != old.fontSize ||
        effectiveFontGeneration(request) != effectiveFontGeneration(old) ||
        request.providerReceiptDigest != old.providerReceiptDigest ||
        request.maxWidth != old.maxWidth || request.lineHeight != old.lineHeight || request.align != old.align ||
        request.tabWidth != old.tabWidth || !old.wrapLines || prior->useUnicodeLineBreaks != options.useUnicodeLineBreaks ||
        prior->emergencyBreakLongRuns != options.emergencyBreakLongRuns ||
        !simpleLTR(context.bidi.paragraph) || !simpleLTR(prior->paragraphFrame.bidiParagraph)) return {};
    const auto safe = [](const std::vector<InlineItem>& items, bool validated) {
        int end = 0;
        for (const auto& item : items) {
            if (!item.sourceRange.isValid() || item.sourceRange.start < end || item.shapedText ||
                !item.textSourceRanges.empty() || item.role != HitRegionRoleNone || !item.url.empty() ||
                !item.interactionOwnerId.empty() || !item.taskMark.empty() || !item.metadata.empty()) return false;
            end = item.sourceRange.end;
            if (item.type == InlineItemType::HardBreak || item.type == InlineItemType::SoftBreak) {
                if (!item.text.empty()) return false;
                continue;
            }
            if (item.type != InlineItemType::TextRun || item.text.empty() ||
                item.text.size() != static_cast<size_t>(item.sourceRange.end - item.sourceRange.start)) return false;
            if (!validated && !simpleMixedText(item.text)) return false;
        }
        return true;
    };
    if (!safe(request.items, simpleTextRun) || !safe(old.items, prior->simpleTextRun)) return {};
    ParagraphResume resume;
    const auto& before = prior->textRuntimes();
    const size_t limit = std::min(old.items.size(), request.items.size());
    for (size_t i = 0; i < limit; ++i) {
        const auto& a = request.items[i];
        const auto& b = old.items[i];
        if (a.type != b.type || !(a.style == b.style) || a.sourceRange.start != b.sourceRange.start) break;
        if (a.type == InlineItemType::TextRun && i + 1 == old.items.size() &&
            a.text.size() > b.text.size() && a.text.compare(0, b.text.size(), b.text) == 0) {
            if (resume.shapedRuntimes >= before.size()) return {};
            // Plain text IDs include the changing source end. They only group
            // adjacent glyphs within a line. The snapshot assigns the current
            // node ID, and safe() above excludes attachments and interactions.
            resume.growing = &before[resume.shapedRuntimes];
            break;
        }
        if (a.text != b.text || a.stableNodeId != b.stableNodeId || a.width != b.width ||
            a.height != b.height || a.depth != b.depth || a.sourceRange.end != b.sourceRange.end) break;
        resume.shapedItems = i + 1;
        if (a.type == InlineItemType::TextRun) ++resume.shapedRuntimes;
        else if (resume.shapedRuntimes && i + 1 < request.items.size()) {
            resume.items = i + 1;
            resume.runtimes = resume.shapedRuntimes;
        }
    }
    if ((!resume.shapedRuntimes && !resume.growing) || resume.shapedRuntimes > before.size()) return {};
    resume.wrapped = &prior->paragraphFrame;
    resume.prior = prior;
    if (!resume.items) return resume;
    const auto cut = context.itemSpans[resume.items - 1].start;
    for (const auto& line : prior->paragraphFrame.lines) {
        if (line.children.empty()) return {};
        ++resume.lines;
        const auto& end = line.children.back();
        if (end.decodedTextOffset == cut && end.item.type == request.items[resume.items - 1].type) return resume;
        if (end.decodedTextOffset >= cut) break;
    }
    return {};
}

// Opaque providers must still see every item. Compare their fresh payloads
// before borrowing layout or paint data, never infer glyphs from advances.
struct RunMatch {
    size_t clusters = 0;
    bool complete = false;
};

RunMatch matchResolvedRun(const FontFallbackRuntimeRun& a, const FontFallbackRuntimeRun& b) {
    if (!a.shaping || !b.shaping || a.sourceRanges || b.sourceRanges ||
        a.textStart != b.textStart || a.textEnd > b.textEnd || a.sourceRangeOffset != b.sourceRangeOffset ||
        a.direction != b.direction || a.embeddingLevel != kBidiLevelLTR || b.embeddingLevel != kBidiLevelLTR ||
        a.script != b.script || a.font.familyName != b.font.familyName || a.font.role != b.font.role ||
        a.font.fontStyle != b.font.fontStyle || a.font.fontSize != b.font.fontSize) return {};
    const auto& x = a.shaping->shapedRun;
    const auto& y = b.shaping->shapedRun;
    if (a.shaping == b.shaping && a.textEnd == b.textEnd) return {x.clusters.size(), true};
    const auto& m = x.verticalMetrics;
    const auto& n = y.verticalMetrics;
    if (a.stableFontId() != b.stableFontId() || x.direction != y.direction ||
        y.text.compare(0, x.text.size(), x.text) != 0 ||
        m.ascent != n.ascent || m.descent != n.descent || m.leading != n.leading || m.lineGap != n.lineGap ||
        m.baseline != n.baseline || m.lineHeight != n.lineHeight || m.source != n.source) return {};
    // A growing single-script run can reshape its last word (e.g. ligatures).
    // Only the leading clusters with identical glyphs and source maps survive.
    size_t glyphs = 0;
    for (; glyphs < std::min(x.glyphs.size(), y.glyphs.size()); ++glyphs) {
        const auto& g = x.glyphs[glyphs];
        const auto& h = y.glyphs[glyphs];
        if (g.glyphId != h.glyphId || g.notdefFallback != h.notdefFallback ||
            g.xOffset != h.xOffset || g.yOffset != h.yOffset || g.xAdvance != h.xAdvance || g.yAdvance != h.yAdvance ||
            g.sourceRange.start != h.sourceRange.start || g.sourceRange.end != h.sourceRange.end) break;
    }
    size_t count = 0;
    for (; count < std::min(x.clusters.size(), y.clusters.size()); ++count) {
        const auto& c = x.clusters[count];
        const auto& d = y.clusters[count];
        if (c.textStart != d.textStart || c.textEnd != d.textEnd || c.glyphStart != d.glyphStart ||
            c.glyphEnd != d.glyphEnd || c.glyphEnd > glyphs || c.sourceRange.start != d.sourceRange.start ||
            c.sourceRange.end != d.sourceRange.end) break;
    }
    return {count, a.textEnd == b.textEnd && x.text.size() == y.text.size() &&
        glyphs == x.glyphs.size() && glyphs == y.glyphs.size() && count == x.clusters.size() &&
        count == y.clusters.size() && x.advanceX == y.advanceX && x.advanceY == y.advanceY};
}

void validateProviderPrefix(ParagraphResume& resume, const std::vector<FontFallbackRuntimeResult>& current) {
    if (!resume.prior) return;
    // A callback can reorder logical source offsets inside the growing item.
    // Never enter that item partway without the built-in shaper's contract.
    resume.growing = nullptr;
    resume.shareLimit = 0;
    const auto& before = resume.prior->textRuntimes();
    for (size_t i = 0; i < resume.runtimes; ++i) {
        const auto& old = before[i].runs;
        if (i >= current.size() || old.size() != current[i].runs.size() ||
            !std::equal(old.begin(), old.end(), current[i].runs.begin(),
                        [](const auto& a, const auto& b) { return matchResolvedRun(a, b).complete; })) {
            resume = {};
            return;
        }
    }
}

struct WrapCursor {
    size_t run = 0;
    size_t cluster = 0;
};

// In the restricted plain-text alphabet two consecutive basic Han (ID)
// characters reset the line-break context, including numeric LB25 fixups.
// Keep both characters for the suffix pass. Never use a guessed byte overlap.
size_t hanPairBefore(const std::string& text, size_t end) {
    if (end > text.size()) return 0;
    const auto han = [&](size_t i) {
        const auto* b = reinterpret_cast<const unsigned char*>(text.data() + i);
        // Valid UTF-8 was checked by simpleMixedText. U+4E00 through U+9FFF.
        return (b[0] == 0xe4 && b[1] >= 0xb8) || (b[0] >= 0xe5 && b[0] <= 0xe9);
    };
    while (end >= 6) {
        if (han(end - 6) && han(end - 3)) return end - 6;
        --end;
    }
    return 0;
}

// A line is closed only when the overflow that chose its final break is
// also inside the immutable prefix. Reopen the next line at its first
// logical cluster, even if that cluster was carried across a soft wrap.
size_t resumeCopiedLines(ParagraphResume& resume, const ParagraphBidiContext& context,
                         const std::vector<FontFallbackRuntimeResult>& current, WrapCursor& cursor) {
    if (!context.simpleTextRun || !resume.growing || !resume.copiedBytes ||
        !resume.prior->simpleTextRun || current.size() != 1) return 0;
    const auto stable = hanPairBefore(context.text, resume.copiedBytes);
    if (!stable) return 0;
    const auto& lines = resume.prior->paragraphFrame.lines;
    const auto& runs = current.front().runs;
    for (size_t i = lines.size() - 1; i > 0; --i) {
        const auto overflow = lines[i - 1].wrapLookaheadEnd;
        if (!overflow || overflow > stable || lines[i].children.empty()) continue;
        const auto& first = lines[i].children.front();
        if (first.runtimeIndex != 0 || first.runIndex >= runs.size() ||
            first.decodedTextOffset > overflow) return 0;
        const auto& run = runs[first.runIndex];
        if (!run.shaping || run.textEnd > resume.copiedBytes) return 0;
        const auto& clusters = run.shaping->shapedRun.clusters;
        const size_t k = first.item.shapedClusterIndex;
        if (k >= clusters.size() || run.textStart + clusters[k].textStart != first.decodedTextOffset) return 0;
        const auto anchor = hanPairBefore(context.text, first.decodedTextOffset);
        if (!anchor) return 0;
        cursor = {first.runIndex, k};
        resume.lines = i;
        return anchor;
    }
    return 0;
}

// Recheck Unicode opportunities through the original overflow, not just
// through the last painted glyph. Never restart in a carried word until
// the restart line itself has been decided by an unchanged input prefix.
WrapCursor extendSoftPrefix(ParagraphResume& resume, const std::vector<FontFallbackRuntimeResult>& current,
                            const ParagraphBidiContext& context, const std::vector<BreakOpportunity>& breaks) {
    if (!resume.growing || resume.items != resume.shapedItems || resume.runtimes >= current.size()) return {};
    const auto& before = resume.growing->runs;
    const auto& runs = current[resume.runtimes].runs;
    const auto& lines = resume.prior->paragraphFrame.lines;
    const size_t start = context.itemSpans[resume.items].start;
    size_t verified = start;
    auto point = breaks.begin();
    size_t run = 0, cluster = 0;
    WrapCursor restart;
    size_t matching = 0;
    for (size_t i = resume.lines; i < lines.size(); ++i) {
        for (const auto& frame : lines[i].children) {
            if (run >= runs.size() || run >= before.size() || frame.runtimeIndex != resume.runtimes ||
                frame.runIndex != run || frame.item.shapedClusterIndex != cluster ||
                frame.decodedTextOffset != verified) return restart;
            if (!cluster) {
                if (before[run].shaping != runs[run].shaping)
                    resume.shareLimit = std::min(resume.shareLimit, i);
                matching = matchResolvedRun(before[run], runs[run]).clusters;
            }
            if (cluster >= matching) return restart;
            const auto& data = runs[run].shaping->shapedRun.clusters;
            const auto& c = data[cluster++];
            if (start + runs[run].textStart + c.textStart != verified || c.textEnd <= c.textStart ||
                c.textEnd > runs[run].textEnd - runs[run].textStart) return restart;
            verified = start + runs[run].textStart + c.textEnd;
            bool allowed = false;
            while (point != breaks.end() && point->offset <= verified) {
                if (point->offset == verified) {
                    if (point->strength == BreakStrength::Must) return restart;
                    allowed |= point->strength == BreakStrength::Allow;
                }
                ++point;
            }
            if (frame.mustBreakAfter || allowed != frame.allowBreakAfter) return restart;
            if (cluster == data.size()) { ++run; cluster = 0; }
            while (resume.lines < i && lines[resume.lines].wrapLookaheadEnd &&
                   lines[resume.lines].wrapLookaheadEnd <= verified) {
                const auto& last = lines[resume.lines++].children.back();
                restart = {last.runIndex, last.item.shapedClusterIndex + 1};
                if (restart.cluster == runs[restart.run].shaping->shapedRun.clusters.size())
                    restart = {restart.run + 1, 0};
            }
        }
    }
    return restart;
}

ParagraphFrame layoutTransactionClusters(const std::shared_ptr<const std::vector<FontFallbackRuntimeResult>>& runtimeOwner, const std::vector<InlineItem>& requestItems, const ParagraphBidiContext& bidiContext, double maxWidth, double lineHeight, Align align, bool wrapLines, double tabWidth, bool useUnicodeLineBreaks, bool emergencyBreakLongRuns, ParagraphResume resume = {}, size_t* resumedLines = nullptr) {
    ParagraphFrame paragraph;
    paragraph.bidiParagraph = bidiContext.bidi.paragraph;
    const auto& runtimes = *runtimeOwner;
    // A synthetic LF resets Unicode line breaking. Include that LF as
    // context and map byte offsets back to the full decoded paragraph.
    // Never cut at a font, script or style boundary.
    std::vector<BreakOpportunity> paragraphBreaks;
    WrapCursor restart;
    size_t anchor = 0;
    if (wrapLines && useUnicodeLineBreaks) {
        anchor = resumeCopiedLines(resume, bidiContext, runtimes, restart);
        const size_t start = resume.items ? bidiContext.itemSpans[resume.items - 1].start : anchor;
        if (anchor || (start && start < bidiContext.text.size() && bidiContext.text[start] == '\n')) {
            paragraphBreaks = LineBreakResolver::collectClusterSafe(bidiContext.text.substr(start));
            for (auto& point : paragraphBreaks) point.offset += start;
        } else {
            paragraphBreaks = LineBreakResolver::collectClusterSafe(bidiContext.text);
        }
    }
    if (!anchor) restart = extendSoftPrefix(resume, runtimes, bidiContext, paragraphBreaks);
    if (resumedLines) *resumedLines = resume.lines;
    std::shared_ptr<const InlineFrameMetadata> growingMetadata;
    if (restart.run || restart.cluster)
        growingMetadata = std::make_shared<const InlineFrameMetadata>(requestItems[resume.items], false);
    if (resume.lines) {
        const auto& lines = resume.prior->paragraphFrame.lines;
        paragraph.lines.reserve(lines.size());
        paragraph.lines.insert(paragraph.lines.end(), lines.begin(), lines.begin() + resume.lines);
        for (size_t i = 0; i < resume.lines; ++i) {
            auto& line = paragraph.lines[i];
            paragraph.width = std::max(paragraph.width, line.width - line.hangingEnd);
            paragraph.height += line.height;
            if (i < resume.shareLimit) continue;
            for (auto& child : line.children.edit()) {
                if (!child.item.isClusterSlice()) continue;
                if (child.runtimeIndex == resume.runtimes) child.item.metadataOwner = growingMetadata;
                const auto& run = runtimes[child.runtimeIndex].runs[child.runIndex];
                child.item.shapedText = std::shared_ptr<const ShapedTextRun>(run.shaping, &run.shapingResult().shapedRun);
            }
        }
    }
    // Most shaped clusters arrive in logical order. Resume at the last
    // lower bound instead of searching the complete paragraph for each one.
    // Bound the walk for reordered runs and large jumps. Do not consume an
    // equal offset: multiple clusters may end at the same byte.
    auto cursor = paragraphBreaks.begin();
    const auto applyBreak = [&](TransactionClusterUnit& unit, size_t paragraphOffset) {
        const auto before = [](const BreakOpportunity& point, size_t offset) { return point.offset < offset; };
        if (cursor != paragraphBreaks.begin() && (cursor - 1)->offset >= paragraphOffset) {
            cursor = std::lower_bound(paragraphBreaks.begin(), cursor, paragraphOffset, before);
        } else {
            for (int step = 0; step < 4 && cursor != paragraphBreaks.end() && cursor->offset < paragraphOffset; ++step)
                ++cursor;
            if (cursor != paragraphBreaks.end() && cursor->offset < paragraphOffset)
                cursor = std::lower_bound(cursor, paragraphBreaks.end(), paragraphOffset, before);
        }
        for (auto point = cursor; point != paragraphBreaks.end() && point->offset == paragraphOffset; ++point) {
            unit.allowBreakAfter = unit.allowBreakAfter || point->strength == BreakStrength::Allow;
            unit.mustBreakAfter = unit.mustBreakAfter || point->strength == BreakStrength::Must;
        }
    };

    std::vector<TransactionClusterUnit> logicalUnits;
    size_t unitCapacity = requestItems.size() - resume.items;
    for (size_t i = resume.runtimes; i < runtimes.size(); ++i) {
        const auto& runtime = runtimes[i];
        const auto begin = i == resume.runtimes ? restart : WrapCursor{};
        for (size_t j = begin.run; j < runtime.runs.size(); ++j) {
            const auto count = runtime.runs[j].shapingResult().shapedRun.clusters.size();
            unitCapacity += std::max<size_t>(1, count - (j == begin.run ? begin.cluster : 0));
        }
    }
    logicalUnits.reserve(unitCapacity);
    size_t runtimeIndex = resume.runtimes;
    size_t sequentialOffset = resume.items ? requestItems[resume.items - 1].sourceRange.end : 0;
    for (size_t itemIndex = resume.items; itemIndex < requestItems.size(); ++itemIndex) {
        const InlineItem& sourceItem = requestItems[itemIndex];
        const ParagraphTextSpan itemSpan = itemIndex < bidiContext.itemSpans.size() ? bidiContext.itemSpans[itemIndex] : ParagraphTextSpan();
        const auto metadata = itemIndex == resume.items && growingMetadata ? growingMetadata :
            std::make_shared<const InlineFrameMetadata>(sourceItem, sourceItem.type != InlineItemType::TextRun);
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
        const WrapCursor begin = itemIndex == resume.items ? restart : WrapCursor{};
        for (size_t runIndex = begin.run; runIndex < runtime.runs.size(); ++runIndex) {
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
            const auto retainedRun = std::shared_ptr<const ShapedTextRun>(run.shaping, &shaped);
            bool emitted = false;
            for (size_t clusterIndex = runIndex == begin.run ? begin.cluster : 0;
                 clusterIndex < shaped.clusters.size(); ++clusterIndex) {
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
            appendTransactionLine(paragraph, std::move(lineUnits), lineHeight, maxWidth, align, bidiContext, wrapLines, resume.wrapped);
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
            const size_t breakCount = lastBreakCount < lineUnits.size() ? lastBreakCount : previousBreakCount;
            if (breakCount > 0) {
                // Consume only this line; the carried tail stays in logical order.
                appendTransactionLine(paragraph, std::move(lineUnits), lineHeight, maxWidth, align, bidiContext, wrapLines, resume.wrapped, breakCount);
                lineUnits.erase(lineUnits.begin(), lineUnits.begin() + breakCount);
                updateLineBreakState(lineUnits, lineWidth, lastBreakCount, tabWidth);
            } else if (emergencyBreakLongRuns) {
                size_t emergencyCount = lineUnits.size() - 1;
                while (emergencyCount > 0 && !emergencyBoundaryAllowed(*lineUnits[emergencyCount - 1], *lineUnits[emergencyCount])) --emergencyCount;
                if (emergencyCount > 0) {
                    appendTransactionLine(paragraph, std::move(lineUnits), lineHeight, maxWidth, align, bidiContext, wrapLines, resume.wrapped, emergencyCount);
                    lineUnits.erase(lineUnits.begin(), lineUnits.begin() + emergencyCount);
                    updateLineBreakState(lineUnits, lineWidth, lastBreakCount, tabWidth);
                }
            }
        }
        if (mustBreakAfter) {
            appendTransactionLine(paragraph, std::move(lineUnits), lineHeight, maxWidth, align, bidiContext, wrapLines, resume.wrapped);
            lineUnits.clear();
            lineWidth = 0.0;
            lastBreakCount = 0;
        }
    }
    appendTransactionLine(paragraph, std::move(lineUnits), lineHeight, maxWidth, align, bidiContext, wrapLines, resume.wrapped);
    if (paragraph.lines.empty()) {
        lineUnits.clear();
        lineUnits.reserve(logicalUnits.size());
        for (auto& unit : logicalUnits) lineUnits.push_back(&unit);
        appendTransactionLine(paragraph, std::move(lineUnits), lineHeight, maxWidth, align, bidiContext, wrapLines, resume.wrapped);
    }
    return paragraph;
}

}

const ParagraphFrame& ParagraphLayoutTransactionResult::frameForProjection(ParagraphFrame& scratch) const {
    if (!inlineFramesReleased) return paragraphFrame;
    // Reprojection (e.g. after a position change) never mutates the old
    // snapshot, calls a font provider or inserts anything into the cache.
    scratch = layoutTransactionClusters(textRuntimeResults, request.items, makeParagraphBidiContext(request.items),
                                        request.maxWidth, request.lineHeight, request.align, request.wrapLines,
                                        request.tabWidth, useUnicodeLineBreaks, emergencyBreakLongRuns);
    return scratch;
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

std::shared_ptr<ParagraphLayoutTransactionResult> ParagraphLayoutTransactionExecutor::executeInCacheNamespace(const ParagraphLayoutTransactionRequest& request,
    const ParagraphLayoutTransactionExecutionOptions& options, uint64_t cacheNamespace,
    const ParagraphLayoutTransactionResult* previous) {
    return executeWithCacheKey(request, options, "runtime|" + std::to_string(cacheNamespace), previous);
}

std::shared_ptr<ParagraphLayoutTransactionResult> ParagraphLayoutTransactionExecutor::executeWithCacheKey(const ParagraphLayoutTransactionRequest& request,
    const ParagraphLayoutTransactionExecutionOptions& options, const std::string& optionsCacheKey,
    const ParagraphLayoutTransactionResult* resumeFrom) {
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
    const ParagraphBidiContext bidiContext = makeParagraphBidiContext(requestItems, resumeFrom, !options.textRuntimeProvider);
    result.simpleTextRun = bidiContext.simpleTextRun;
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
    auto resume = resumeParagraph(request, options, bidiContext, resumeFrom, result.simpleTextRun);
    std::vector<FontFallbackRuntimeResult> runtimeResults;
    runtimeResults.reserve(static_cast<size_t>(std::count_if(requestItems.begin(), requestItems.end(), [](const InlineItem& item) {
        return item.type == InlineItemType::TextRun && !item.text.empty();
    })));
    if (resume.prior && !options.textRuntimeProvider) {
        const auto& before = resume.prior->textRuntimes();
        runtimeResults.insert(runtimeResults.end(), before.begin(), before.begin() + resume.shapedRuntimes);
#if defined(DEBUG) && DEBUG
        for (auto& runtime : runtimeResults) {
            runtime.profile = {};
            runtime.profile.reusedShapingRuns = runtime.runs.size();
        }
#endif
    }
    for (size_t itemIndex = options.textRuntimeProvider ? 0 : resume.shapedItems; itemIndex < requestItems.size(); ++itemIndex) {
        const InlineItem& item = requestItems[itemIndex];
        if (item.type != InlineItemType::TextRun || item.text.empty()) continue;
        runtimeOptions.paragraphTextOffset = itemIndex < bidiContext.itemSpans.size() ? bidiContext.itemSpans[itemIndex].start : 0;
        FontFallbackRuntimeResult runtime = options.textRuntimeProvider
            ? options.textRuntimeProvider(item, runtimeOptions)
            : textRuntime_->shapeWithPrevious(item, runtimeOptions,
                                              itemIndex == resume.shapedItems ? resume.growing : nullptr,
                                              itemIndex == resume.shapedItems ? &resume.copiedBytes : nullptr);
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
    result.useUnicodeLineBreaks = options.useUnicodeLineBreaks;
    result.emergencyBreakLongRuns = options.emergencyBreakLongRuns;
    if (options.textRuntimeProvider) validateProviderPrefix(resume, result.textRuntimes());
    result.paragraphFrame = layoutTransactionClusters(result.textRuntimeResults, requestItems, bidiContext, request.maxWidth, request.lineHeight, request.align, request.wrapLines, request.tabWidth,
                                                       options.useUnicodeLineBreaks, options.emergencyBreakLongRuns, resume, &result.resumedLines);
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
