//
//  paragraph_projection_fixtures.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once
#include "ParagraphFragmentBuilder.h"
#include "GlyphRunPaint.h"
#include "Color.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <tuple>

namespace paragraph_projection_test {
inline bool close(double left, double right) { return std::abs(left - right) < 0.0001; }

inline md::ParagraphLayoutTransactionResult transaction(bool separateRuntimes = false) {
    md::ParagraphLayoutTransactionResult result;
    result.request.generation = 7;
    result.request.fontGeneration = 9;
    result.published = true;
    result.finalState = md::ParagraphLayoutTransactionState::Completed;
    result.publicationOutcome = md::TextPublicationOutcome::Committed;
    auto runtimes = std::make_shared<std::vector<md::FontFallbackRuntimeResult>>(separateRuntimes ? 2 : 1);
    result.textRuntimeResults = runtimes;
    md::LineFrame line;
    line.height = 24.0;
    for (size_t index = 0; index < 2; ++index) {
        md::InlineItem item;
        item.text = "x"; // Identical text and source token deliberately cannot identify a font.
        item.sourceRange = {20, 28};
        item.interactionOwnerId = "same-owner";
        md::ShapedTextRun shaped;
        shaped.text = item.text;
        shaped.advanceX = 10.0;
        md::GlyphPosition glyph;
        glyph.glyphId = index == 0 ? 101 : 202;
        glyph.xAdvance = 10.0;
        glyph.sourceRange = item.sourceRange;
        shaped.glyphs.push_back(glyph);
        shaped.clusters.push_back({0, 1, 0, 1, item.sourceRange});
        md::FontFallbackRuntimeRun run;
        run.text = item.text;
        run.textStart = index;
        run.textEnd = index + 1;
        run.sourceRange = item.sourceRange;
        run.stableFontId = index == 0 ? "font-A" : "font-B";
        run.font.familyName = index == 0 ? "FamilyA" : "FamilyB";
        run.font.fontSize = index == 0 ? 14 : 22;
        run.font.fontStyle = index == 0 ? md::Font::PLAIN : md::Font::BOLD;
        run.font.role = index == 0 ? md::FontFallbackRole::Primary : md::FontFallbackRole::Emoji;
        auto shaping = std::make_shared<md::HarfBuzzAdapterResult>();
        shaping->shapedRun = shaped;
        run.shaping = std::move(shaping);
        auto& runtime = (*runtimes)[separateRuntimes ? index : 0];
        runtime.ready = true;
        runtime.item = item;
        runtime.runs.push_back(run);
        md::InlineFrame frame;
        frame.item = item;
        frame.item.shapedText = std::make_shared<const md::ShapedTextRun>(shaped);
        frame.sourceRange = item.sourceRange;
        frame.runtimeIndex = separateRuntimes ? index : 0;
        frame.runIndex = separateRuntimes ? 0 : index;
        frame.decodedTextOffset = index == 0 ? 11 : 12;
        frame.x = index * 10.0;
        frame.y = 4.0;
        frame.height = 16.0;
        frame.depth = 4.0;
        frame.baseline = 20.0;
        frame.width = 10.0;
        line.children.push_back(frame);
        result.request.items.push_back(item);
    }
    line.width = 20.0;
    result.paragraphFrame.lines.push_back(line);
    result.paragraphFrame.width = 20.0;
    result.paragraphFrame.height = 24.0;
    return result;
}

inline bool exactFontAndOffsetProvenance(bool separateRuntimes) {
    auto input = transaction(separateRuntimes);
    std::reverse(input.paragraphFrame.lines.front().children.begin(), input.paragraphFrame.lines.front().children.end());
    const auto projection = md::ParagraphFragmentBuilder::build(input);
    if (!projection.ready() || projection.fragments.size() != 2) return false;
    const auto& second = projection.fragments[0];
    const auto& first = projection.fragments[1];
    return first.text == second.text && first.sourceRange.start == second.sourceRange.start &&
        first.sourceRange.end == second.sourceRange.end && first.stableFontId == "font-A" &&
        second.stableFontId == "font-B" && first.fontName == "FamilyA" && second.fontName == "FamilyB" &&
        first.fontSize == 14 && second.fontSize == 22 && first.fontStyle == md::Font::PLAIN &&
        second.fontStyle == md::Font::BOLD && !first.containsColorGlyphs && second.containsColorGlyphs &&
        first.retainedGlyphRun->glyphs.front().glyphId == 101 && second.retainedGlyphRun->glyphs.front().glyphId == 202 &&
        first.retainedGlyphRun->fontName == first.fontName && second.retainedGlyphRun->fontName == second.fontName &&
        first.decodedTextOffset == 11 && second.decodedTextOffset == 12;
}

inline bool paintOffsetPreservesLocalGeometryAndSource() {
    auto input = transaction();
    for (auto& frame : input.paragraphFrame.lines.front().children) {
        auto metadata = std::make_shared<md::InlineFrameMetadata>(frame.item.semantics());
        metadata->style.underline = true;
        metadata->style.strikethrough = true;
        frame.item.metadataOwner = std::move(metadata);
    }
    const auto local = md::ParagraphFragmentBuilder::build(input);
    const auto shifted = md::ParagraphFragmentBuilder::build(input, md::LayoutEnvironment(), 37.0, 91.0);
    if (!local.ready() || !shifted.ready() || local.fragments.size() != shifted.fragments.size()) return false;
    for (size_t index = 0; index < local.fragments.size(); ++index) {
        const auto& a = local.fragments[index];
        const auto& b = shifted.fragments[index];
        if (!close(a.rect.x, b.rect.x) || !close(a.rect.y, b.rect.y) || !close(a.rect.width, b.rect.width) ||
            !close(a.rect.height, b.rect.height) || !close(a.baseline, b.baseline) ||
            a.sourceRange.start != b.sourceRange.start || a.sourceRange.end != b.sourceRange.end ||
            a.decodedTextOffset != b.decodedTextOffset || a.type != b.type) return false;
        if (!a.retainedGlyphRun) continue;
        if (!b.retainedGlyphRun || a.retainedGlyphRun == b.retainedGlyphRun) return false;
        const auto& first = *a.retainedGlyphRun;
        const auto& second = *b.retainedGlyphRun;
        if (!close(second.originX, first.originX + 37.0) || !close(second.baselineY, first.baselineY + 91.0) ||
            first.glyphs.size() != second.glyphs.size() || first.clusters.size() != second.clusters.size()) return false;
        for (size_t glyphIndex = 0; glyphIndex < first.glyphs.size(); ++glyphIndex) {
            const auto& x = first.glyphs[glyphIndex];
            const auto& y = second.glyphs[glyphIndex];
            if (!close(y.x, x.x + 37.0) || !close(y.y, x.y + 91.0) || x.glyphId != y.glyphId ||
                x.sourceRange.start != y.sourceRange.start || x.sourceRange.end != y.sourceRange.end) return false;
        }
    }
    return close(input.paragraphFrame.lines.front().children.front().x, 0.0) &&
        close(input.paragraphFrame.lines.front().children.front().baseline, 20.0);
}

inline bool missingOrInvalidProvenanceIsRejected() {
    for (int invalid = 0; invalid < 3; ++invalid) {
        auto input = transaction();
        auto& frame = input.paragraphFrame.lines.front().children.back();
        if (invalid == 0) frame.runtimeIndex = std::numeric_limits<size_t>::max();
        if (invalid == 1) frame.runtimeIndex = input.textRuntimes().size();
        if (invalid == 2) frame.runIndex = input.textRuntimes().front().runs.size();
        const auto projection = md::ParagraphFragmentBuilder::build(input);
        if (projection.ready() || projection.issues.size() != 1 ||
            projection.issues.front().kind != md::ParagraphFragmentIssueKind::MissingFontIdentity) return false;
    }
    return true;
}

inline bool combinedDecorationsConsumeStyle() {
    auto input = transaction();
    for (auto& frame : input.paragraphFrame.lines.front().children) {
        auto metadata = std::make_shared<md::InlineFrameMetadata>(frame.item.semantics());
        metadata->style.underline = true;
        metadata->style.strikethrough = true;
        frame.item.metadataOwner = std::move(metadata);
    }
    auto style = std::make_shared<md::MarkdownLayoutStyle>();
    style->underlineWidth = 3.0;
    style->underlineBottomPaddingFactor = 2.0;
    style->strikeThroughWidth = 4.0;
    style->underlineColor = std::make_shared<md::Color>();
    style->strikeThroughColor = std::make_shared<md::Color>();
    md::LayoutEnvironment environment;
    environment.markdownStyle = style;
    const auto projection = md::ParagraphFragmentBuilder::build(input, environment);
    if (!projection.ready()) return false;
    size_t underlines = 0;
    size_t strikes = 0;
    size_t texts = 0;
    for (const auto& item : projection.fragments) {
        if (item.type != md::FrameTypeRule) {
            if (!item.text.empty()) {
                ++texts;
                if (item.styleToken != "text.strikethrough.underline") return false;
            }
            continue;
        }
        if (item.interactionOwnerId != "same-owner" || !close(item.rect.width, 20.0)) return false;
        if (item.semantic == md::RenderSemantic::Underline) {
            ++underlines;
            if (!close(item.rect.y, 18.0) || !close(item.rect.height, 3.0) || item.foregroundColor != style->underlineColor) return false;
        } else if (item.semantic == md::RenderSemantic::Strikethrough) {
            ++strikes;
            if (!close(item.rect.y, 12.8) || !close(item.rect.height, 4.0) || item.foregroundColor != style->strikeThroughColor) return false;
        } else return false;
    }
    return texts == 2 && underlines == 1 && strikes == 1;
}

inline bool decorationDefaultsAndClampsMatchInlineRules() {
    for (int mode = 0; mode < 3; ++mode) {
        auto input = transaction();
        for (auto& frame : input.paragraphFrame.lines.front().children) {
            auto metadata = std::make_shared<md::InlineFrameMetadata>(frame.item.semantics());
            metadata->style.underline = true;
            metadata->style.strikethrough = true;
            frame.item.metadataOwner = std::move(metadata);
        }
        md::LayoutEnvironment environment;
        if (mode != 0) {
            auto style = std::make_shared<md::MarkdownLayoutStyle>();
            style->underlineWidth = style->strikeThroughWidth = mode == 1 ? -2.0 : 40.0;
            style->underlineBottomPaddingFactor = mode == 1 ? 0.0 : 2.0;
            environment.markdownStyle = style;
        }
        const auto projection = md::ParagraphFragmentBuilder::build(input, environment);
        if (!projection.ready()) return false;
        size_t rules = 0;
        for (const auto& item : projection.fragments) {
            if (item.type != md::FrameTypeRule) continue;
            ++rules;
            const double thickness = mode == 0 ? 1.0 : (mode == 1 ? 0.5 : 40.0);
            const double y = item.semantic == md::RenderSemantic::Underline
                ? (mode == 0 ? 23.0 : (mode == 1 ? 23.5 : 4.0))
                : 4.0 + std::max(0.0, (20.0 - thickness) * 0.55);
            if (!close(item.rect.height, thickness) || !close(item.rect.y, y) || item.foregroundColor) return false;
        }
        if (rules != 2) return false;
    }
    return true;
}

// Differential reference keeps the old independent per-cluster conversion.
inline bool sharedClusterPaintMatchesSplitReference() {
    const std::vector<std::string> texts = {"office", "e\xCC\x81", u8"👩🏽‍💻", u8"שלום", u8"لا", "&<\n"};
    for (const auto& text : texts) for (bool rtl : {false, true}) for (bool dense : {false, true}) for (bool invalid : {false, true}) {
        md::InlineItem input = md::InlineItem::textRun(text, {100, 100 + static_cast<int>(text.size())});
        if (dense) for (size_t i = 0; i < text.size(); ++i) input.textSourceRanges.push_back({200 + static_cast<int>(i / 3), 207 + static_cast<int>(i / 3)});
        md::TextShaperOptions options;
        options.fontName = "fixture";
        options.fontSize = 17;
        options.direction = rtl ? md::TextDirection::RightToLeft : md::TextDirection::LeftToRight;
        auto run = std::make_shared<md::ShapedTextRun>(md::FallbackTextShaper().shape(input, options));
        // Also exercise a multi-byte ligature-like cluster with more than one glyph.
        if (text == "office" && run->clusters.size() >= 3) {
            run->clusters[1].textEnd = run->clusters[2].textEnd;
            run->clusters[1].glyphEnd = run->clusters[2].glyphEnd;
            run->clusters.erase(run->clusters.begin() + 2);
        }
        for (size_t i = 0; i < run->glyphs.size(); ++i) {
            run->glyphs[i].xOffset = double(i) * 0.25;
            run->glyphs[i].yOffset = -double(i) * 0.125;
            if (invalid && i % 2 == 0) run->glyphs[i].sourceRange = {};
        }
        for (size_t index = 0; index < run->clusters.size(); ++index) {
            auto& cluster = run->clusters[index];
            if (invalid) cluster.sourceRange = {};
            const auto local = run->itemForCluster(input, cluster);
            md::InlineFrameItem item(local);
            item.shapedText = run;
            item.shapedClusterIndex = index;
            const auto expected = md::GlyphRunPaintContract::build(*local.shapedText, options, 37, 91);
            md::GlyphRunPaintContract actual;
            actual.reset(item, options, 37, 91);
            if (actual.text != expected.text || actual.direction != expected.direction || actual.advanceX != expected.advanceX || actual.advanceY != expected.advanceY || actual.hasResolvedGlyphIds != expected.hasResolvedGlyphIds || actual.sourceRange.start != expected.sourceRange.start || actual.sourceRange.end != expected.sourceRange.end || actual.glyphs.size() != expected.glyphs.size() || actual.clusters.size() != expected.clusters.size()) return false;
            for (size_t i = 0; i < actual.glyphs.size(); ++i) {
                const auto& a = actual.glyphs[i]; const auto& b = expected.glyphs[i];
                if (std::tie(a.glyphIndex,a.clusterIndex,a.glyphId,a.x,a.y,a.xAdvance,a.yAdvance,a.sourceRange.start,a.sourceRange.end) != std::tie(b.glyphIndex,b.clusterIndex,b.glyphId,b.x,b.y,b.xAdvance,b.yAdvance,b.sourceRange.start,b.sourceRange.end)) return false;
            }
            for (size_t i = 0; i < actual.clusters.size(); ++i) {
                const auto& a = actual.clusters[i]; const auto& b = expected.clusters[i];
                if (std::tie(a.clusterIndex,a.utf8Start,a.utf8End,a.utf16Start,a.utf16End,a.scalarStart,a.scalarEnd,a.graphemeStart,a.graphemeEnd,a.glyphStart,a.glyphEnd,a.sourceRange.start,a.sourceRange.end) != std::tie(b.clusterIndex,b.utf8Start,b.utf8End,b.utf16Start,b.utf16End,b.scalarStart,b.scalarEnd,b.graphemeStart,b.graphemeEnd,b.glyphStart,b.glyphEnd,b.sourceRange.start,b.sourceRange.end)) return false;
            }
        }
    }
    return true;
}
}
