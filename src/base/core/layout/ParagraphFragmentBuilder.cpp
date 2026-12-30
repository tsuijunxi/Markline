//
//  ParagraphFragmentBuilder.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ParagraphFragmentBuilder.h"

#include "GlyphRunPaint.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>

namespace md {
namespace {


bool sourceRangesAgree(SourceRange left, SourceRange right) {
    if (!left.isValid() || !right.isValid()) return false;
    // Parser-synthesized indentation can share a source edge without owning bytes.
    if (left.start == left.end || right.start == right.end) return left.start == right.start && left.end == right.end;
    return left.start < right.end && right.start < left.end;
}

const FontFallbackRuntimeRun* runtimeRunForFrame(const ParagraphLayoutTransactionResult& transaction, const InlineFrame& frame) {
    if (frame.runtimeIndex >= transaction.textRuntimes().size()) return nullptr;
    const auto& runs = transaction.textRuntimes()[frame.runtimeIndex].runs;
    return frame.runIndex < runs.size() ? &runs[frame.runIndex] : nullptr;
}

bool batchableFrame(const InlineFrame& frame, TextSlice text) {
    const auto& style = frame.item.semantics().style;
    if (frame.item.type != InlineItemType::TextRun || text.empty() || !(frame.width >= 0.0) || style.code ||
        style.underline || style.strikethrough || !frame.hasShapedText()) return false;
    const auto& shaped = frame.shapedText();
    return shaped.direction == TextDirection::LeftToRight && (frame.item.isClusterSlice() || text.equals(shaped.text));
}

// Both frames have already passed batchableFrame in the caller.
bool adjacentBatchableFrames(const InlineFrame& left, const InlineFrame& right, const ParagraphLayoutTransactionResult& transaction) {
    if (left.runtimeIndex != right.runtimeIndex || left.runIndex != right.runIndex) {
        const auto* a = runtimeRunForFrame(transaction, left);
        const auto* b = runtimeRunForFrame(transaction, right);
        if (!a || !b || a->stableFontId().empty() || a->stableFontId() != b->stableFontId() ||
            a->font.familyName != b->font.familyName || a->font.fontStyle != b->font.fontStyle || a->font.fontSize != b->font.fontSize) return false;
        // A matching alias/key alone does not prove two provider faces agree.
        if (!a->shapingResult().retainedFont.sharesBackingWith(b->shapingResult().retainedFont) ||
            a->shapingResult().retainedFont.faceIndex != b->shapingResult().retainedFont.faceIndex) return false;
    }
    // Clusters of one source inline item share immutable semantic storage.
    // Keep the value comparison for equivalent fields from independent owners.
    bool sameSemantics = left.item.metadataOwner == right.item.metadataOwner;
    if (!sameSemantics) {
        const auto& a = left.item.semantics();
        const auto& b = right.item.semantics();
        sameSemantics = a.style == b.style && a.role == b.role && a.url == b.url &&
            a.taskMark == b.taskMark && a.interactionOwnerId == b.interactionOwnerId && a.stableNodeId == b.stableNodeId;
    }
    // Each edge is stored as float. Sum in double and allow only storage rounding.
    const double rightEdge = static_cast<double>(left.x) + left.width;
    const double edgeTolerance = std::max(1e-6, std::numeric_limits<float>::epsilon() *
        (std::abs(static_cast<double>(left.x)) + std::abs(static_cast<double>(left.width)) + std::abs(static_cast<double>(right.x))));
    return sameSemantics && left.item.sourceRange.isValid() && right.item.sourceRange.isValid() && left.item.sourceRange.end == right.item.sourceRange.start &&
        left.decodedTextOffset != std::numeric_limits<size_t>::max() &&
        left.decodedTextOffset + left.item.text().size() == right.decodedTextOffset &&
        left.baseline == right.baseline && left.y == right.y && static_cast<double>(left.height) + left.depth == static_cast<double>(right.height) + right.depth &&
        std::abs(rightEdge - right.x) <= edgeTolerance;
}

void addIssue(ParagraphFragmentProjection& projection, ParagraphFragmentIssueKind kind, SourceRange range) {
    ParagraphFragmentIssue issue;
    issue.kind = kind;
    issue.machineReason = ParagraphFragmentBuilder::issueKindName(kind);
    issue.sourceRange = range;
    projection.issues.push_back(std::move(issue));
}

#if defined(DEBUG) && DEBUG
std::string styleTokenFor(const InlineStyle& style) {
    if (style.code) return "code.inline";
    std::string token;
    if (style.bold) token += ".bold";
    if (style.italic) token += ".italic";
    if (style.strikethrough) token += ".strikethrough";
    if (style.underline) token += ".underline";
    if (style.scriptPosition == InlineScriptPosition::Subscript) token += ".subscript";
    if (style.scriptPosition == InlineScriptPosition::Superscript) token += ".superscript";
    return token.empty() ? std::string() : "text" + token;
}

#endif

void appendDecorationFragment(ParagraphFragmentProjection& projection, const InlineFrame& frame, const FrameRenderItem& text, const LayoutEnvironment& environment, bool underline, int& fragmentId) {
    static const MarkdownLayoutStyle defaults;
    const MarkdownLayoutStyle& markdownStyle = environment.markdownStyle ? *environment.markdownStyle : defaults;
    const double thickness = std::max(0.5, underline ? markdownStyle.underlineWidth : markdownStyle.strikeThroughWidth);
    const double offset = thickness * std::max(1.0, markdownStyle.underlineBottomPaddingFactor);
    const auto& color = underline ? markdownStyle.underlineColor : markdownStyle.strikeThroughColor;
#if defined(DEBUG) && DEBUG
    const std::string style = underline ? "text-decoration.underline" : "text-decoration.strike";
#endif
    const RenderSemantic semantic = underline ? RenderSemantic::Underline : RenderSemantic::Strikethrough;
    const double y = text.rect.y + (underline ? std::max(0.0, text.rect.height - offset) : std::max(0.0, (text.rect.height - thickness) * 0.55));
    const FrameRect rect = {text.rect.x, y, text.rect.width, thickness};
    for (auto fragment = projection.fragments.draft().rbegin(); fragment != projection.fragments.draft().rend(); ++fragment) {
        if (fragment->type != FrameTypeRule || fragment->semantic != semantic || fragment->lineIndex != text.lineIndex || fragment->interactionData().interactionOwnerId != frame.item.semantics().interactionOwnerId || fragment->rect.height != thickness || fragment->foregroundColor != color) continue;
        if (std::abs(fragment->rect.y - rect.y) > 0.5 || rect.x > fragment->rect.x + fragment->rect.width + 0.5) break;
        const double right = std::max(fragment->rect.x + fragment->rect.width, rect.x + rect.width);
        fragment->rect.x = std::min(fragment->rect.x, rect.x);
        fragment->rect.width = right - fragment->rect.x;
        if (frame.item.sourceRange.isValid()) {
            if (!fragment->sourceRange.isValid()) fragment->sourceRange = frame.item.sourceRange;
            else {
                fragment->sourceRange.start = std::min(fragment->sourceRange.start, frame.item.sourceRange.start);
                fragment->sourceRange.end = std::max(fragment->sourceRange.end, frame.item.sourceRange.end);
            }
        }
        return;
    }

    FrameRenderItem rule;
    rule.id = fragmentId++;
    rule.type = FrameTypeRule;
    rule.rect = rect;
    rule.lineIndex = text.lineIndex;
    rule.paintOrder = rule.id;
    rule.role = frame.item.semantics().role;
    rule.setInteractionData(frame.item.semantics().interactionOwnerId, frame.item.semantics().url, frame.item.semantics().taskMark);
#if defined(DEBUG) && DEBUG
    rule.styleToken = style;
#endif
    rule.semantic = semantic;
    rule.sourceRange = frame.item.sourceRange;
    rule.foregroundColor = color;
    projection.fragments.push_back(std::move(rule));
}

void appendInlineCodeBackgrounds(ParagraphFragmentProjection& projection, const LineFrame& line, const LayoutEnvironment& environment, int lineIndex, int& fragmentId) {
    size_t start = 0;
    while (start < line.children.size()) {
        if (!line.children[start].item.semantics().style.code) {
            ++start;
            continue;
        }
        size_t end = start + 1;
        while (end < line.children.size() && line.children[end].item.semantics().style.code && line.children[end].item.semantics().interactionOwnerId == line.children[start].item.semantics().interactionOwnerId) ++end;
        const InlineFrame& first = line.children[start];
        const InlineFrame& last = line.children[end - 1];
        const double left = first.x - (first.inlineCodeLeadingPadding ? kInlineCodeHorizontalPadding : 0.0);
        const double right = static_cast<double>(last.x) + last.width - (last.inlineCodeTrailingPadding ? kInlineCodeOuterSpacing : 0.0);

        FrameRenderItem background;
        background.id = fragmentId++;
        background.type = FrameTypeInline;
        background.rect = {left, line.y, std::max(0.0, right - left), line.height};
        background.lineIndex = lineIndex;
        background.paintOrder = background.id;
#if defined(DEBUG) && DEBUG
        background.styleToken = "code.inline.background";
#endif
        background.semantic = RenderSemantic::InlineCodeBackground;
        background.role = first.item.semantics().role;
        background.setInteractionData(first.item.semantics().interactionOwnerId, first.item.semantics().url, first.item.semantics().taskMark);
        background.sourceRange = first.item.sourceRange;
        for (size_t index = start + 1; index < end; ++index) {
            const SourceRange& range = line.children[index].item.sourceRange;
            if (!range.isValid()) continue;
            if (!background.sourceRange.isValid()) background.sourceRange = range;
            else {
                background.sourceRange.start = std::min(background.sourceRange.start, range.start);
                background.sourceRange.end = std::max(background.sourceRange.end, range.end);
            }
        }
        if (environment.markdownStyle) background.backgroundColor = environment.markdownStyle->codeBackgroundColor;
        projection.fragments.push_back(std::move(background));
        start = end;
    }
}

} // namespace

void ParagraphFragments::seal() {
    size_t offset = 0;
    while (offset + capacity <= tail_.size()) {
        auto page = std::make_shared<Page>();
        page->items.reserve(capacity);
        for (size_t j = 0; j < capacity; ++j) {
            auto& item = tail_[offset++];
            if (item.type == FrameTypeInline && !item.textData().text.empty()) ++page->text;
            if (item.type == FrameTypeCustomView || item.type == FrameTypeLine) page->other = true;
            if (item.retainedGlyphRun) {
                ++page->runs;
                page->glyphs += item.retainedGlyphRun->glyphs.size();
            }
            page->items.push_back(std::move(item));
        }
        pages_.push_back(std::move(page));
    }
    if (offset) {
        Buffer remaining(std::make_move_iterator(tail_.begin() + offset), std::make_move_iterator(tail_.end()));
        tail_.swap(remaining);
    }
}

size_t ParagraphFragments::share(const ParagraphFragments& from, size_t lines, size_t& runs, size_t& glyphs) {
    for (const auto& page : from.pages_) {
        if (static_cast<size_t>(page->items.back().lineIndex) >= lines) break;
        pages_.push_back(page);
        runs += page->runs;
        glyphs += page->glyphs;
    }
    return prefix();
}

bool ParagraphFragments::validCounts(size_t runs, size_t glyphs) const {
    size_t text = 0;
    bool other = false;
    for (const auto& page : pages_) {
        text += page->text;
        other |= page->other;
    }
    for (const auto& item : tail_) {
        if (item.type == FrameTypeInline && !item.textData().text.empty()) ++text;
        other |= item.type == FrameTypeCustomView || item.type == FrameTypeLine;
    }
    return (text || other) && runs == text && (!text || glyphs);
}

bool ParagraphFragmentProjection::ready() const {
    return schemaVersion == kParagraphFragmentSchemaVersion && fontGeneration > 0 && fragments.validCounts(retainedRunCount, glyphCount) &&
        publicationOutcome == TextPublicationOutcome::Committed && publicationReceipt.outcome == publicationOutcome &&
        shapingInvocationCount == 0 && sourceMapReady && immutableGlyphPayloadReady && issues.empty();
}

const char* ParagraphFragmentBuilder::issueKindName(ParagraphFragmentIssueKind kind) {
    switch (kind) {
        case ParagraphFragmentIssueKind::TransactionNotReady: return "transaction-not-ready";
        case ParagraphFragmentIssueKind::MissingRetainedGlyphRun: return "missing-retained-glyph-run";
        case ParagraphFragmentIssueKind::MissingFontIdentity: return "missing-font-identity";
        case ParagraphFragmentIssueKind::UnresolvedGlyphId: return "unresolved-glyph-id";
        case ParagraphFragmentIssueKind::SourceRangeMismatch: return "source-range-mismatch";
    }
    return "transaction-not-ready";
}

ParagraphFragmentProjection ParagraphFragmentBuilder::build(const ParagraphLayoutTransactionResult& transaction) {
    return build(transaction, LayoutEnvironment());
}

ParagraphFragmentProjection ParagraphFragmentBuilder::build(const ParagraphLayoutTransactionResult& transaction, const LayoutEnvironment& environment, double paintOffsetX, double paintOffsetY, bool coalesceText) {
    return buildWithPrefix(transaction, environment, paintOffsetX, paintOffsetY, coalesceText, nullptr);
}

ParagraphFragmentProjection ParagraphFragmentBuilder::buildWithPrefix(const ParagraphLayoutTransactionResult& transaction,
    const LayoutEnvironment& environment, double paintOffsetX, double paintOffsetY, bool coalesceText,
    const ParagraphFragmentProjection* previous) {
    ParagraphFragmentProjection projection;
    projection.fontGeneration = transaction.request.fontGeneration == 0 ? transaction.request.generation : transaction.request.fontGeneration;
    projection.documentGeneration = transaction.request.generation;
    projection.providerRolloverReceipt = transaction.providerRolloverReceipt;
    projection.publicationOutcome = transaction.publicationOutcome;
    projection.publicationReceipt.documentGeneration = transaction.request.generation;
    projection.publicationReceipt.providerRolloverGeneration = transaction.providerRolloverReceipt.generation;
    projection.publicationReceipt.providerRolloverSequence = transaction.providerRolloverReceipt.sequence;
    projection.publicationReceipt.outcome = transaction.publicationOutcome;
    if (!transaction.ready()) {
        addIssue(projection, ParagraphFragmentIssueKind::TransactionNotReady, transaction.request.sourceRange());
        return projection;
    }

    ParagraphFrame scratch;
    const auto& inputFrame = transaction.frameForProjection(scratch);
    // Estimate the output groups rather than reserving a large per-character buffer.
    struct GroupCapacity {
        const InlineFrame* first;
        const InlineFrame* last;
        size_t glyphs;
        size_t clusters;
        size_t textBytes;
    };
    std::vector<GroupCapacity> groupCapacities;
    // Keep fresh publication receipts. Only immutable per-line paint payloads
    // can outlive their transaction, never an earlier document or projection.
    size_t retained = 0;
    if (previous && previous->fontGeneration == projection.fontGeneration &&
        previous->providerRolloverReceipt.generation == projection.providerRolloverReceipt.generation &&
        previous->providerRolloverReceipt.sequence == projection.providerRolloverReceipt.sequence &&
        previous->ready() && transaction.resumedLines < inputFrame.lines.size()) {
        projection.reusedLines = transaction.resumedLines;
        retained = projection.fragments.share(previous->fragments, projection.reusedLines,
                                              projection.retainedRunCount, projection.glyphCount);
        while (retained < previous->fragments.size() &&
               static_cast<size_t>(previous->fragments[retained].lineIndex) < projection.reusedLines)
            ++retained;
    }
    if (coalesceText) groupCapacities.reserve(inputFrame.lines.size() - projection.reusedLines);
    size_t fragmentCapacity = retained;
    for (size_t index = projection.reusedLines; index < inputFrame.lines.size(); ++index) {
        const auto& line = inputFrame.lines[index];
        const bool visible = std::any_of(line.children.begin(), line.children.end(), [](const InlineFrame& frame) {
            return frame.item.type == InlineItemType::TextRun || frame.item.isAttachment();
        });
        if (!visible) ++fragmentCapacity;
        if (!coalesceText) { fragmentCapacity += line.children.size(); continue; }
        const InlineFrame* previous = nullptr;
        for (const auto& frame : line.children) {
            const auto text = frame.item.text();
            const bool batchable = batchableFrame(frame, text);
            const bool startsGroup = !batchable || !previous || !adjacentBatchableFrames(*previous, frame, transaction);
            if (startsGroup) ++fragmentCapacity;
            if (batchable) {
                const auto& shaped = *frame.item.shapedText;
                const auto range = frame.item.glyphRange();
                const size_t glyphs = range.second - range.first;
                const size_t clusters = frame.item.isClusterSlice() ? 1 : shaped.clusters.size();
                if (startsGroup) groupCapacities.push_back({&frame, &frame, glyphs, clusters, text.size()});
                else {
                    auto& capacity = groupCapacities.back();
                    capacity.last = &frame;
                    capacity.glyphs += glyphs;
                    capacity.clusters += clusters;
                    capacity.textBytes += text.size();
                }
            }
            previous = batchable ? &frame : nullptr;
        }
    }
    projection.fragments.reserve(fragmentCapacity);

    bool allSourceRangesReady = true;
    bool allPayloadsImmutable = true;
    for (size_t i = projection.fragments.size(); i < retained; ++i) {
        const auto& fragment = previous->fragments[i];
        projection.fragments.push_back(fragment);
        if (fragment.retainedGlyphRun) {
            ++projection.retainedRunCount;
            projection.glyphCount += fragment.retainedGlyphRun->glyphs.size();
        }
    }
    int fragmentId = static_cast<int>(retained);
    size_t nextGroup = 0;
    GlyphRunPaintContract glyphRun;
    for (size_t lineIndex = projection.reusedLines; lineIndex < inputFrame.lines.size(); ++lineIndex) {
        const LineFrame& line = inputFrame.lines[lineIndex];
        const InlineFrame* previousFrame = nullptr;
        const InlineFrame* precedingFrame = nullptr;
        const GroupCapacity* activeGroup = nullptr;
        std::shared_ptr<GlyphRunPaintContract> previousGlyphs;
        size_t previousFragment = 0;
        appendInlineCodeBackgrounds(projection, line, environment, static_cast<int>(lineIndex), fragmentId);
        const bool hasVisibleContent = std::any_of(line.children.begin(), line.children.end(), [](const InlineFrame& frame) {
            return frame.item.type == InlineItemType::TextRun || frame.item.isAttachment();
        });
        if (!hasVisibleContent) {
            FrameRenderItem blank;
            blank.id = fragmentId++;
            blank.type = FrameTypeLine;
            blank.rect = {0.0, line.y, line.width, line.height};
            blank.baseline = line.y + line.baseline;
            blank.lineIndex = static_cast<int>(lineIndex);
            blank.sourceRange = transaction.request.sourceRange();
            allSourceRangesReady = allSourceRangesReady && blank.sourceRange.isValid();
            projection.fragments.push_back(std::move(blank));
        }
        for (const InlineFrame& frame : line.children) {
            const auto text = frame.item.text();
            const GroupCapacity* capacity = nullptr;
            if (nextGroup < groupCapacities.size() && groupCapacities[nextGroup].first == &frame) {
                capacity = &groupCapacities[nextGroup++];
                activeGroup = capacity;
            } else if (activeGroup && &frame > activeGroup->last) activeGroup = nullptr;
            // The prepass already checked adjacent frames. Skipped invalid frames
            // still need the original comparison against the last emitted frame.
            const bool consecutive = previousFrame && previousFrame == precedingFrame;
            precedingFrame = &frame;
            if (frame.item.isAttachment()) {
                FrameRenderItem item;
                item.id = fragmentId++;
                item.type = FrameTypeCustomView;
                item.stableNodeId = frame.item.semantics().stableNodeId;
                item.rect = {frame.x, frame.y, frame.width, static_cast<double>(frame.height) + frame.depth};
                item.baseline = frame.baseline;
                item.lineIndex = static_cast<int>(lineIndex);
                item.sourceRange = frame.item.sourceRange;
                item.role = frame.item.semantics().role;
                const auto& data = frame.item.semantics();
                const auto source = frame.item.type == InlineItemType::InlineImage
                    ? data.metadata.find("src") : data.metadata.end();
                item.setInteractionData(data.interactionOwnerId, data.url, data.taskMark, {},
                                        source == data.metadata.end() ? std::string() : source->second);
                allSourceRangesReady = allSourceRangesReady && frame.item.sourceRange.isValid();
                projection.fragments.push_back(std::move(item));
                continue;
            }
            if (frame.item.type != InlineItemType::TextRun) continue;
            if (!frame.hasShapedText()) {
                addIssue(projection, ParagraphFragmentIssueKind::MissingRetainedGlyphRun, frame.item.sourceRange);
                continue;
            }
            const FontFallbackRuntimeRun* runtimeRun = runtimeRunForFrame(transaction, frame);
            if (!runtimeRun || runtimeRun->stableFontId().empty()) {
                addIssue(projection, ParagraphFragmentIssueKind::MissingFontIdentity, frame.item.sourceRange);
                continue;
            }
            TextShaperOptions options;
            options.fontName = runtimeRun->font.familyName;
            options.fontStyle = runtimeRun->font.fontStyle;
            options.fontSize = runtimeRun->font.fontSize;
            const auto& shaped = frame.shapedText();
            options.direction = shaped.direction;
            glyphRun.reset(frame.item, options, frame.x + paintOffsetX, frame.baseline + paintOffsetY);
            if (glyphRun.empty()) {
                addIssue(projection, ParagraphFragmentIssueKind::MissingRetainedGlyphRun, frame.item.sourceRange);
                continue;
            }
            if (!glyphRun.hasResolvedGlyphIds) {
                addIssue(projection, ParagraphFragmentIssueKind::UnresolvedGlyphId, frame.item.sourceRange);
                continue;
            }
            if (!sourceRangesAgree(glyphRun.sourceRange, frame.item.sourceRange)) {
                addIssue(projection, ParagraphFragmentIssueKind::SourceRangeMismatch, frame.item.sourceRange);
                continue;
            }

            const auto glyphRange = frame.item.glyphRange();
            const bool textNotdef = std::any_of(shaped.glyphs.begin() + glyphRange.first, shaped.glyphs.begin() + glyphRange.second,
                [](const GlyphPosition& glyph) { return glyph.notdefFallback; });
            const bool containsColorGlyphs = !textNotdef &&
                (runtimeRun->font.role == FontFallbackRole::Emoji || runtimeRun->script == UnicodeScript::Emoji);
            projection.glyphCount += glyphRun.glyphs.size();
            allSourceRangesReady = allSourceRangesReady && glyphRun.sourceRange.isValid();
            const bool batchable = activeGroup && !glyphRun.clusters.empty();
            if (batchable && previousFrame && previousGlyphs && previousFragment + 1 == projection.fragments.size() &&
                (consecutive ? !capacity : adjacentBatchableFrames(*previousFrame, frame, transaction)) && projection.fragments[previousFragment].textData().containsColorGlyphs == containsColorGlyphs) {
                previousGlyphs->append(glyphRun);
                auto& previous = projection.fragments.edit(previousFragment);
                previous.rect.width = static_cast<double>(frame.x) + frame.width - previous.rect.x;
                previous.sourceRange.end = frame.item.sourceRange.end;
                previousFrame = &frame;
                continue;
            }

            FrameRenderItem item;
            item.id = fragmentId++;
            item.type = FrameTypeInline;
            item.rect = {frame.x - (frame.inlineCodeLeadingPadding ? kInlineCodeHorizontalPadding : 0.0), frame.y, frame.width - (frame.inlineCodeLeadingPadding ? kInlineCodeOuterSpacing : 0.0) - (frame.inlineCodeTrailingPadding ? kInlineCodeOuterSpacing : 0.0), static_cast<double>(frame.height) + frame.depth};
            item.baseline = frame.baseline;
            item.lineIndex = static_cast<int>(lineIndex);
            item.paintOrder = item.id;
            item.role = frame.item.semantics().role;
            item.setInteractionData(frame.item.semantics().interactionOwnerId, frame.item.semantics().url, frame.item.semantics().taskMark);
#if defined(DEBUG) && DEBUG
            item.styleToken = styleTokenFor(frame.item.semantics().style);
#endif
            item.semantic = frame.item.semantics().style.code ? RenderSemantic::InlineCode : RenderSemantic::None;
            glyphRun.textPaint.fontName = runtimeRun->font.familyName;
            glyphRun.textPaint.fontSize = runtimeRun->font.fontSize;
            glyphRun.textPaint.fontStyle = runtimeRun->font.fontStyle;
            item.inlineCodePaddingResolved = true;
            item.inlineCodeLeadingPadding = frame.inlineCodeLeadingPadding;
            item.inlineCodeTrailingPadding = frame.inlineCodeTrailingPadding;
            item.sourceRange = frame.item.sourceRange;
            item.decodedTextOffset = frame.decodedTextOffset;
            if (frame.item.semantics().role == HitRegionRoleLink && environment.markdownStyle) item.foregroundColor = environment.markdownStyle->linkForegroundColor;
            glyphRun.textPaint.glyphSchemaVersion = kGlyphPaintSchemaVersion;
            glyphRun.textPaint.stableFontId = runtimeRun->stableFontId();
            glyphRun.textPaint.fontGeneration = projection.fontGeneration;
            glyphRun.textPaint.providerRolloverGeneration = projection.providerRolloverReceipt.generation;
            glyphRun.textPaint.providerRolloverSequence = projection.providerRolloverReceipt.sequence;
            glyphRun.textPaint.containsColorGlyphs = containsColorGlyphs;
            auto retainedGlyphs = std::make_shared<GlyphRunPaintContract>(std::move(glyphRun));
            if (capacity) {
                retainedGlyphs->glyphs.reserve(capacity->glyphs);
                retainedGlyphs->clusters.reserve(capacity->clusters);
                retainedGlyphs->textPaint.text.reserve(capacity->textBytes);
            }
            item.setTextData(std::shared_ptr<const FrameTextPaintData>(retainedGlyphs, &retainedGlyphs->textPaint));
            item.retainedGlyphRun = retainedGlyphs;
            ++projection.retainedRunCount;
            allPayloadsImmutable = allPayloadsImmutable && item.retainedGlyphRun && item.textData().glyphSchemaVersion == kGlyphPaintSchemaVersion && item.textData().fontGeneration > 0;
            const size_t textFragmentIndex = projection.fragments.size();
            projection.fragments.push_back(std::move(item));
            previousFrame = batchable ? &frame : nullptr;
            previousGlyphs = batchable ? std::move(retainedGlyphs) : nullptr;
            previousFragment = textFragmentIndex;
            if (frame.item.semantics().style.underline) appendDecorationFragment(projection, frame, projection.fragments[textFragmentIndex], environment, true, fragmentId);
            if (frame.item.semantics().style.strikethrough) appendDecorationFragment(projection, frame, projection.fragments[textFragmentIndex], environment, false, fragmentId);
        }
    }
    if (coalesceText && environment.reusableSourcePrefixEnd >= 0) projection.fragments.seal();
    projection.sourceMapReady = allSourceRangesReady && !projection.fragments.empty();
    projection.immutableGlyphPayloadReady = allPayloadsImmutable && !projection.fragments.empty();
    return projection;
}

} // namespace md
