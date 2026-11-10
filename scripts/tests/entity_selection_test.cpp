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
    result.text = item.text;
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
