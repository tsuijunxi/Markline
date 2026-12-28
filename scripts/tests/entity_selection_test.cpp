//
//  entity_selection_test.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "MarkdownParser.h"
#include "InlineContent.h"
#include "SelectionResolver.h"
#include "SelectionController.h"
#include "RenderSnapshot.h"
#include "LeafRenderNode.h"
#include "GlyphRunPaint.h"
#include "UnicodeUtil.h"

#include <algorithm>
#include <cstdlib>
#include <iostream>

namespace {
void require(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "entity selection: " << message << '\n';
        std::exit(1);
    }
}

std::shared_ptr<const md::RenderSnapshot> snapshot(std::vector<md::FrameRenderItem> fragments) {
    md::LeafRenderNode root({}, md::RenderNodeKind::Document);
    root.setRect({0, 0, 320, 40});
    for (auto& fragment : fragments) {
        auto child = std::make_unique<md::LeafRenderNode>(md::IntrinsicSize{}, md::RenderNodeKind::Text);
        child->setRect(fragment.rect);
        fragment.rect = {0, 0, fragment.rect.width, fragment.rect.height};
        child->setLocalRenderItems({fragment});
        root.appendChild(std::move(child));
    }
    return md::RenderSnapshot::build(root);
}

md::FrameRenderItem fragment(const md::InlineItem& item, md::ShapedTextRun shaped, double x,
                            const std::string& font, size_t decodedOffset, int line = 0) {
    md::FrameRenderItem result;
    result.type = md::FrameTypeText;
    result.editTextData().text = item.text;
    result.sourceRange = item.sourceRange;
    result.rect = {x, line * 20.0, shaped.advanceX, 16};
    result.baseline = line * 20.0 + 12;
    result.lineIndex = line;
    result.decodedTextOffset = decodedOffset;
    md::TextShaperOptions options;
    options.fontName = font;
    result.retainedGlyphRun = std::make_shared<md::GlyphRunPaintContract>(
        md::GlyphRunPaintContract::build(shaped, options, x, result.baseline));
    return result;
}

md::FallbackTextShaper shaper() {
    return md::FallbackTextShaper([](int32_t codePoint) {
        const auto category = md::unicodeCategory(codePoint);
        if (!category.empty() && (category.front() == 'M' || category == "Cf")) return 0.0;
        return codePoint == 'j' ? 4.0 : 10.0;
    });
}
}

void testEntitySelection() {
    const std::vector<std::pair<std::string, std::string>> cases = {
        {"a&fjlig;b", "afjb"}, {"&fjlig;&fjlig;", "fjfj"}, {"a&amp;b", "a&b"},
        {"&NotEqualTilde;", "\xE2\x89\x82\xCC\xB8"}, {"&acE;", "\xE2\x88\xBE\xCC\xB3"},
        {"a&NotEqualTilde;b", "a\xE2\x89\x82\xCC\xB8" "b"}, {"a&acE;b", "a\xE2\x88\xBE\xCC\xB3" "b"}
    };
    for (const auto& fixture : cases) {
        for (bool splitRuns : {false, true}) {
            md::MarkdownParser parser;
            parser.parse(fixture.first);
            std::vector<md::FrameRenderItem> fragments;
            double x = 0;
            size_t decodedOffset = 0;
            for (const auto& item : md::buildInlineItems(*parser.rootNode())) {
                auto shaped = shaper().shape(item, {});
                if (splitRuns) {
                    // Each cluster has a distinct retained run, as after a
                    // font/script fallback boundary. Combining runs have zero width.
                    size_t localOffset = 0;
                    for (const auto& cluster : shaped.splitInlineItem(item)) {
                        const auto local = *cluster.shapedText;
                        fragments.push_back(fragment(cluster, local, x, "font-" + std::to_string(fragments.size()), decodedOffset + localOffset));
                        x += local.advanceX;
                        localOffset += cluster.text.size();
                    }
                } else {
                    // HarfBuzz may enumerate clusters in visual rather than logical order.
                    std::reverse(shaped.clusters.begin(), shaped.clusters.end());
                    fragments.push_back(fragment(item, shaped, x, "single-font", decodedOffset));
                    x += shaped.advanceX;
                }
                decodedOffset += item.text.size();
            }
            // Fragment/paint order must not decide the order of decoded text.
            std::reverse(fragments.begin(), fragments.end());
            const auto layout = snapshot(fragments);
            const auto selection = md::SelectionResolver::resolve(*layout, fixture.first,
                md::EventPoint(0, 8), md::EventPoint(1000, 8), md::SelectionGranularity::Grapheme);
            require(selection.valid(), fixture.first + " invalid selection");
            require(selection.selectedText == fixture.second,
                fixture.first + " selected=" + selection.selectedText);
            require(selection.sourceRange.start == 0 && selection.sourceRange.end == static_cast<int>(fixture.first.size()),
                fixture.first + " source range");
        }
    }

    // A tall inline image remains one unit, independently of its alt text or URL.
    {
        const std::string source = "A![private alt](private.png)B";
        md::FrameRenderItem a, image, b;
        a.type = b.type = md::FrameTypeText;
        a.editTextData().text = "A"; a.sourceRange = {0, 1}; a.rect = {0, 0, 10, 16};
        image.type = md::FrameTypeCustomView; image.setInteractionData({}, {}, {}, {}, "private.png");
        image.editTextData().text = "private alt"; image.sourceRange = {1, static_cast<int>(source.size()) - 1};
        image.rect = {10, 0, 80, 100};
        b.editTextData().text = "B"; b.sourceRange = {static_cast<int>(source.size()) - 1, static_cast<int>(source.size())};
        b.rect = {90, 0, 10, 16};
        const auto layout = snapshot({a, image, b});
        md::SelectionResolver resolver(*layout, source);
        require(resolver.selectAll().selectedText == "A[图片]B", "mixed image select-all copy");
        for (const auto granularity : {md::SelectionGranularity::Grapheme, md::SelectionGranularity::Word}) {
            require(resolver.resolve({50, 8}, {50, 8}, granularity).selectedText == "[图片]", "inline image hit lost to nearby text");
            require(resolver.resolve({50, 90}, {50, 90}, granularity).selectedText == "[图片]", "tall image lower hit");
            require(resolver.resolve({5, 8}, {5, 8}, granularity).selectedText == "A", "word expanded into image");
            const auto forward = resolver.resolve({5, 8}, {95, 8}, granularity);
            const auto backward = resolver.resolve({95, 8}, {5, 8}, granularity);
            require(forward.selectedText == "A[图片]B" && backward.selectedText == forward.selectedText && backward.backward,
                "cross-image drag selection order");
            require(forward.fragments.size() == 3, "image highlight merged with adjacent text");
        }
        require(resolver.findText("AB").empty() && resolver.findText("[图片]").empty() && resolver.findText("private").empty(),
            "search crossed image or matched hidden metadata");
        require(resolver.findText("A").size() == 1 && resolver.findText("B").size() == 1, "text search beside image changed");
        image.setInteractionData({}, {}, {});
        const auto customLayout = snapshot({a, image, b});
        require(md::SelectionResolver(*customLayout, source).selectAll().selectedText.find("[图片]") == std::string::npos,
            "generic custom attachment treated as image");
    }

    {
        const std::string source = "alpha\n\nbeta";
        md::FrameRenderItem first, last;
        first.type = last.type = md::FrameTypeText;
        first.editTextData().text = "alpha"; first.sourceRange = {0, 5}; first.rect = {0, 0, 50, 16};
        last.editTextData().text = "beta"; last.sourceRange = {7, 11}; last.rect = {0, 100, 40, 16};
        const auto layout = snapshot({first, last});
        md::SelectionResolver resolver(*layout, source);
        md::SelectionController controller;
        auto step = [&](md::SelectionPhase phase, md::EventPoint anchor, md::EventPoint focus, uint64_t generation = 1) {
            return controller.transition(resolver, generation, phase, anchor, focus, md::SelectionGranularity::Word);
        };
        require(!step(md::SelectionPhase::Start, {10, -1000}, {10, -1000}).active(), "blank-space start created a selection");
        require(step(md::SelectionPhase::Start, {10, 8}, {10, 8}).snapshot.selectedText == "alpha", "initial word selection");
        for (const auto point : {md::EventPoint{-200, -1000}, md::EventPoint{200, 40}}) {
            require(step(md::SelectionPhase::Change, {10, 8}, point).snapshot.selectedText == "alpha", "selection vanished in margin or paragraph gap");
        }
        require(step(md::SelectionPhase::Change, {10, 8}, {1000, 1000}).snapshot.selectedText == source, "drag below content did not clamp");
        require(step(md::SelectionPhase::Change, {10, 8}, {10, 8}).snapshot.selectedText == "alpha", "drag could not re-enter content");
        require(step(md::SelectionPhase::End, {10, 8}, {1000, 1000}).active(), "release outside cancelled selection");
        step(md::SelectionPhase::Start, {10, 108}, {10, 108});
        const auto backward = step(md::SelectionPhase::End, {10, 108}, {-100, -1000});
        require(backward.active() && backward.snapshot.backward && backward.snapshot.selectedText == source, "backward out-of-bounds selection");
        require(!step(md::SelectionPhase::Change, {10, 8}, {10, 8}, 2).active(), "stale publication remained selectable");
        step(md::SelectionPhase::Start, {10, 8}, {10, 8}, 2);
        require(!step(md::SelectionPhase::Cancel, {10, 8}, {10, 8}, 2).active(), "explicit cancellation did not clear");
    }

    md::InlineItem entity = md::InlineItem::textRun("fj", {0, 7});
    entity.textSourceRanges.assign(2, {0, 7});
    const auto pieces = shaper().shape(entity, {}).splitInlineItem(entity);
    for (bool rtl : {false, true}) {
        auto first = *pieces[0].shapedText;
        auto second = *pieces[1].shapedText;
        if (rtl) first.direction = second.direction = md::TextDirection::RightToLeft;
        const auto layout = snapshot({fragment(pieces[1], second, rtl ? 0 : 10, "j-font", 1),
                                      fragment(pieces[0], first, rtl ? 4 : 0, "f-font", 0)});
        const auto selection = md::SelectionResolver::resolve(*layout, "&fjlig;",
            md::EventPoint(rtl ? 2 : 12, 8), md::EventPoint(rtl ? 2 : 12, 8), md::SelectionGranularity::Grapheme);
        require(selection.selectedText == "fj", "partial hit must select the whole atomic entity in logical order");
        require(selection.sourceRange.start == 0 && selection.sourceRange.end == 7, "partial entity range");
        require(selection.startPosition.caretRect.x == (rtl ? 13 : -1) &&
                selection.endPosition.caretRect.x == (rtl ? -1 : 13), "atomic entity caret boundaries");
    }

    md::InlineItem control = md::InlineItem::textRun("\xE2\x80\x8D", {0, 8});
    control.textSourceRanges.assign(control.text.size(), {0, 8});
    const auto controlLayout = snapshot({fragment(control, shaper().shape(control, {}), 0, "control-font", 0)});
    require(!md::SelectionResolver::resolve(*controlLayout, "&#x200D;", md::EventPoint(0, 8),
        md::EventPoint(0, 8), md::SelectionGranularity::Grapheme).valid(), "pure format control became selectable");
}
