//
//  inline_frame_geometry_test.cpp
//  Markline
//
//  Created by tsuijunxi on 12/13/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "paragraph_projection_fixtures.h"
#include "ParagraphLayoutTransaction.h"
#include <cassert>
#include <iostream>
#include <type_traits>

namespace {
void testFractionalEdgesKeepCoalescing() {
    for (double origin : {100.1, 10000.123456, 100000.123456}) {
        auto input = paragraph_projection_test::transaction();
        auto runtimes = std::make_shared<std::vector<md::FontFallbackRuntimeResult>>(input.textRuntimes());
        input.textRuntimeResults = runtimes;
        auto bytes = std::make_shared<const std::vector<uint8_t>>(std::initializer_list<uint8_t>{1, 2, 3});
        const double advance = 1.000123456;
        for (size_t i = 0; i < 2; ++i) {
            auto& frame = input.paragraphFrame.lines.front().children[i];
            auto& run = (*runtimes)[frame.runtimeIndex].runs[frame.runIndex];
            frame.item.sourceRange = {20 + static_cast<int>(i), 21 + static_cast<int>(i)};
            frame.decodedTextOffset = i;
            frame.x = static_cast<float>(origin + i * advance);
            frame.width = static_cast<float>(advance);
            auto shaped = std::make_shared<md::ShapedTextRun>(*frame.item.shapedText);
            shaped->advanceX = advance;
            shaped->glyphs.front().xAdvance = advance;
            frame.item.width = advance;
            shaped->glyphs.front().sourceRange = frame.item.sourceRange;
            shaped->clusters.front().sourceRange = frame.item.sourceRange;
            frame.item.shapedText = shaped;
            auto shaping = std::make_shared<md::HarfBuzzAdapterResult>(run.shapingResult());
            shaping->shapedRun = *shaped;
            shaping->retainedFont.sharedData = bytes;
            run.shaping = shaping;
            shaping->retainedFont.cacheKey = "same-font"; run.font.familyName = "same-family";
            run.font.fontSize = 14; run.font.fontStyle = 0;
            run.font.role = md::FontFallbackRole::Primary; run.script = md::UnicodeScript::Latin;
        }
        const auto merged = md::ParagraphFragmentBuilder::build(input, md::LayoutEnvironment(), 0, 0, true);
        assert(merged.ready() && merged.fragments.size() == 1);
        assert(merged.fragments.front().textData().text == "xx" && merged.glyphCount == 2);
        assert(merged.fragments.front().sourceRange.start == 20 && merged.fragments.front().sourceRange.end == 22);
        input.paragraphFrame.lines.front().children[1].x += 0.5f;
        const auto gap = md::ParagraphFragmentBuilder::build(input, md::LayoutEnvironment(), 0, 0, true);
        assert(gap.ready() && gap.fragments.size() == 2);
    }
}

void testLineAccumulationUsesOriginalAdvances() {
    md::ParagraphLayoutTransactionExecutor executor(nullptr);
    md::ParagraphLayoutTransactionExecutionOptions options;
    options.textRuntimeProvider = [](const md::InlineItem& item, const md::FontFallbackRuntimeOptions& input) {
        md::FontFallbackRuntimeResult result;
        result.ready = result.bidiSourceMapReady = result.fontFallbackCommitReady = result.fontIdentityReady = true;
        result.completeTextCoverage = true; result.committedShapingTransactionCount = 1;
        md::FontFallbackRuntimeRun run;
        run.textEnd = item.text.size(); run.sourceRange = item.sourceRange;
         run.font.familyName = "fractional-font";
        auto shaping = std::make_shared<md::HarfBuzzAdapterResult>();
        shaping->retainedFont.cacheKey = "fractional-font";
        shaping->shapedRun = md::FallbackTextShaper([](int32_t) { return 1.000123456; }).shape(item, input.shaperOptions);
        run.shaping = shaping; result.runs.push_back(std::move(run));
        return result;
    };
    md::ParagraphLayoutTransactionRequest request;
    request.transactionId = "float-storage-precise-layout"; request.fontFamily = "fractional-font";
    request.fontSize = 14; request.maxWidth = 10000; request.lineHeight = 18.123456;
    request.wrapLines = false; request.allowCacheReuse = false; request.cacheResult = false;
    request.items.push_back(md::InlineItem::textRun(std::string(3000, 'a'), {0, 3000}));
    for (auto align : {md::Align::Left, md::Align::Right, md::Align::Center}) {
        request.align = align;
        const auto result = executor.execute(request, options);
        assert(result.ready() && result.paragraphFrame.lines.size() == 1);
        const auto& line = result.paragraphFrame.lines.front();
        assert(line.children.size() == 3000);
        double expected = 0;
        for (const auto& glyph : result.textRuntimes().front().runs.front().shapingResult().shapedRun.glyphs) expected += glyph.xAdvance;
        assert(std::abs(line.width - expected) < 1e-9);
        assert(std::abs(result.paragraphFrame.width - expected) < 1e-9);
        assert(line.children.front().item.sourceRange.start == 0 && line.children.back().item.sourceRange.end == 3000);
    }
}

void testBorrowedClusterTextAndFallbackLifetimes() {
    auto source = md::InlineItem::textRun(std::string(u8"A😀é") + std::string("\0Z", 2));
    source.sourceRange = {50, 50 + static_cast<int>(source.text.size())};
    auto run = std::make_shared<const md::ShapedTextRun>(md::FallbackTextShaper().shape(source, md::TextShaperOptions()));
    auto metadata = std::make_shared<const md::InlineFrameMetadata>(source, false);
    assert(metadata->fallbackText.empty());
    std::vector<md::InlineFrameItem> retained;
    std::string reconstructed;
    for (size_t i = 0; i < run->clusters.size(); ++i) {
        md::InlineFrameItem item;
        item.shapedText = run; item.shapedClusterIndex = i; item.metadataOwner = metadata;
        const auto slice = item.text();
        const auto& cluster = run->clusters[i];
        assert(slice.data() == run->text.data() + cluster.textStart);
        assert(slice.size() == cluster.textEnd - cluster.textStart);
        reconstructed.append(slice.data(), slice.size()); retained.push_back(std::move(item));
    }
    assert(reconstructed == source.text);
    const auto* bytes = run->text.data();
    run.reset(); metadata.reset(); source.text = "replaced";
    assert(retained.front().text().data() == bytes && retained.front().text().equals("A"));
    auto invalid = retained.front(); invalid.shapedClusterIndex = 999999;
    assert(invalid.text().empty());
    auto clipped = std::make_shared<md::ShapedTextRun>(); clipped->text = "abc";
    clipped->clusters.push_back({1, 100, 0, 0, {}});
    invalid.shapedText = clipped; invalid.shapedClusterIndex = 0;
    assert(invalid.text().equals("bc"));

    md::InlineItem fallback = md::InlineItem::glue(3.0); fallback.text = std::string("a\0b", 3);
    fallback.url = "https://example.com"; fallback.style.underline = true;
    auto semantics = std::make_shared<const md::InlineFrameMetadata>(fallback, false);
    md::InlineFrameItem owned(md::InlineItem(fallback), semantics);
    fallback.text = "changed"; semantics.reset();
    const auto text = owned.text();
    assert(text.size() == 3 && text.data()[1] == '\0');
    assert(owned.semantics().style.underline && owned.semantics().url == "https://example.com");
    const auto copy = owned; owned = {};
    assert(copy.text().size() == 3 && copy.text().data()[2] == 'b');
    std::cout << "borrowed frame text: Unicode/NUL slices, pointer sharing, bounds and independent fallback lifetimes passed\n";
}

}

void testInlineFrameGeometry() {
    static_assert(std::is_same<decltype(md::InlineFrame().x), float>::value, "frame storage must be compact");
    static_assert(std::is_same<decltype(md::LineFrame().width), double>::value, "line accumulation must stay precise");
    static_assert(std::is_same<decltype(md::InlineFrameItem().width), double>::value, "original advances must stay precise");
    testBorrowedClusterTextAndFallbackLifetimes();
    testFractionalEdgesKeepCoalescing();
    testLineAccumulationUsesOriginalAdvances();
    assert(paragraph_projection_test::exactFontAndOffsetProvenance(false));
    assert(paragraph_projection_test::exactFontAndOffsetProvenance(true));
    assert(paragraph_projection_test::paintOffsetPreservesLocalGeometryAndSource());
    assert(paragraph_projection_test::missingOrInvalidProvenanceIsRejected());
    assert(paragraph_projection_test::combinedDecorationsConsumeStyle());
    assert(paragraph_projection_test::decorationDefaultsAndClampsMatchInlineRules());
    assert(paragraph_projection_test::sharedClusterPaintMatchesSplitReference());
    std::cout << "compact InlineFrame: fractional coalescing, real gaps, precise accumulation, glyph and source mappings passed\n";
}
