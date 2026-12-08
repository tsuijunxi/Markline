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

namespace paragraph_projection_test {
inline bool close(double left, double right) { return std::abs(left - right) < 0.0001; }

inline md::ParagraphLayoutTransactionResult transaction(bool separateRuntimes = false) {
    md::ParagraphLayoutTransactionResult result;
    result.request.generation = 7;
    result.request.fontGeneration = 9;
    result.published = true;
    result.finalState = md::ParagraphLayoutTransactionState::Completed;
    result.publicationOutcome = md::TextPublicationOutcome::Committed;
    result.textRuntimeResults.resize(separateRuntimes ? 2 : 1);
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
        run.shaping.shapedRun = shaped;
        auto& runtime = result.textRuntimeResults[separateRuntimes ? index : 0];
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
        frame.item.style.underline = true;
        frame.item.style.strikethrough = true;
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
        if (invalid == 1) frame.runtimeIndex = input.textRuntimeResults.size();
        if (invalid == 2) frame.runIndex = input.textRuntimeResults.front().runs.size();
        const auto projection = md::ParagraphFragmentBuilder::build(input);
        if (projection.ready() || projection.issues.size() != 1 ||
            projection.issues.front().kind != md::ParagraphFragmentIssueKind::MissingFontIdentity) return false;
    }
    return true;
}

inline bool combinedDecorationsConsumeStyle() {
    auto input = transaction();
    for (auto& frame : input.paragraphFrame.lines.front().children) {
        frame.item.style.underline = true;
        frame.item.style.strikethrough = true;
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
            frame.item.style.underline = true;
            frame.item.style.strikethrough = true;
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
}

