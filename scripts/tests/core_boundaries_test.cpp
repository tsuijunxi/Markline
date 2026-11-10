//
//  core_boundaries_test.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "MLBuildParam.h"
#include "BuildAccessGuard.h"
#include "BlockViewport.h"
#include "ResourceSizeRegistry.h"
#include "HarfBuzzGlyphRunProduction.h"
#include "ScriptLanguageResolver.h"
#include "UnicodePositionMap.h"

#include <cassert>
#include <cmath>
#include <fstream>
#include <iterator>
#include <limits>
#include <thread>

using namespace md;

static void testBuildAccessGuard() {
    std::atomic_flag active = ATOMIC_FLAG_INIT;
    std::atomic_flag independent = ATOMIC_FLAG_INIT;
    const auto rejected = [&] {
        try { BuildAccessGuard nested(active, "test"); }
        catch (const std::logic_error&) { return true; }
        return false;
    };
    {
        BuildAccessGuard outer(active, "test");
        assert(rejected());
        bool concurrentRejected = false;
        std::thread other([&] {
            BuildAccessGuard separate(independent, "independent");
            concurrentRejected = rejected();
        });
        other.join();
        assert(concurrentRejected);
        assert(rejected()); // A failed acquisition must not release the outer operation.
    }
    try {
        BuildAccessGuard access(active, "test");
        throw std::runtime_error("build failure");
    } catch (const std::runtime_error&) {}
    std::thread next([&] { BuildAccessGuard access(active, "next-thread"); });
    next.join();
}

static void testResourceCache() {
    ResourceSizeRegistry cache(2, 8);
    assert(!cache.publish("", {10, 20}));
    assert(!cache.publish("bad", {std::numeric_limits<double>::quiet_NaN(), 20}));
    assert(cache.generation() == 0);
    assert(cache.publish("a", {10, 20}));
    assert(cache.publish("b", {30, 40}));
    assert(cache.intrinsicSize("a").width == 10);
    const auto generation = cache.generation();
    assert(!cache.publish("a", {10.5, 20.5}));
    assert(cache.generation() == generation);
    assert(cache.publish("c", {50, 60}));
    assert(cache.intrinsicSize("b").width == 0);
    assert(cache.intrinsicSize("a").width == 10);
    assert(cache.generation() == generation + 1);
    assert(cache.publish("a", {11, 20}));
    assert(cache.intrinsicSize("a").width == 11);
    const auto beforeDepthUpdate = cache.generation();
    assert(cache.publish("a", {11, 20, 2}));
    assert(cache.intrinsicSize("a").depth == 2);
    assert(cache.generation() == beforeDepthUpdate + 1);
    assert(!cache.publish("a", {11, 20, 2.5}));
    assert(cache.generation() == beforeDepthUpdate + 1);
    assert(!cache.publish("oversized", {10, 20}));
    assert(cache.intrinsicSize("a").width == 11);
    cache.clear();
    const auto cleared = cache.generation();
    cache.clear();
    assert(cache.generation() == cleared);
    assert(cache.intrinsicSize("a").width == 0);

    ResourceSizeRegistry byteBound(10, 4);
    assert(byteBound.publish("aa", {1, 2}));
    assert(byteBound.publish("bb", {3, 4}));
    assert(byteBound.publish("ccc", {5, 6}));
    assert(byteBound.intrinsicSize("aa").width == 0);
    assert(byteBound.intrinsicSize("bb").width == 0);
    assert(byteBound.intrinsicSize("ccc").width == 5);
    ResourceSizeRegistry disabled(0);
    assert(!disabled.publish("a", {1, 2}));
    ResourceSizeRegistry noBytes(1, 0);
    assert(!noBytes.publish("a", {1, 2}));

    ResourceSizeRegistry concurrent(8, 64);
    const auto worker = [&concurrent](int id) {
        for (int i = 0; i < 1000; ++i) {
            const auto key = std::to_string((i + id) % 16);
            concurrent.publish(key, {double(i + 1), 20});
            concurrent.intrinsicSize(key);
            concurrent.generation();
            if (i % 100 == 0) concurrent.clear();
        }
    };
    std::thread first(worker, 0), second(worker, 1);
    first.join();
    second.join();
}

static void testProductionContract(const char* fontPath) {
    std::ifstream font(fontPath, std::ios::binary);
    assert(font.good());
    const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(font)), {});
    HarfBuzzFontProvider provider = [&bytes](const HarfBuzzFontRequest&) {
        return HarfBuzzFontBlob::fromBytes("fixture", 0, 2048, bytes);
    };
    HarfBuzzAdapterOptions options;
    options.sourceRange = {10, 16};
    HarfBuzzFontRequest request;
    request.familyName = "fixture";
    const auto normal = HarfBuzzShapingTransactionResult::execute("office", {}, request, provider, options);
    assert(normal.readyToPublish());
    const auto& metrics = normal.contract.adapterResult.shapedRun.verticalMetrics;
    assert(metrics.source == VerticalMetricsSource::HarfBuzzFont);
    assert(metrics.ascent + metrics.descent > 0.0);
    assert(metrics.lineHeight >= metrics.ascent + metrics.descent);
    const auto parts = normal.contract.adapterResult.shapedRun.splitInlineItem(InlineItem::textRun("office", {10, 16}));
    assert(!parts.empty());
    assert(parts.front().shapedText->verticalMetrics.ascent == metrics.ascent);
    assert(!normal.contract.hasFallbackRun);
    assert(normal.contract.fallbackRun.glyphs.empty());
    const auto diagnostic = HarfBuzzShapingTransactionResult::execute("office", {}, request, provider, options, true);
    assert(diagnostic.readyToPublish());
    assert(diagnostic.contract.hasFallbackRun);
    assert(!diagnostic.contract.fallbackRun.glyphs.empty());
    assert(normal.contract.adapterResult.shapedRun.advanceX == diagnostic.contract.adapterResult.shapedRun.advanceX);
    assert(normal.contract.adapterResult.shapedRun.glyphs.size() == diagnostic.contract.adapterResult.shapedRun.glyphs.size());

    auto invalid = normal.contract.adapterResult;
    invalid.shapedRun.clusters.front().glyphEnd = invalid.shapedRun.glyphs.size() + 1;
    assert(!HarfBuzzGlyphRunProductionContract::build(invalid).readyForProduction());
    invalid = normal.contract.adapterResult;
    invalid.shapedRun.glyphs.clear();
    assert(!HarfBuzzGlyphRunProductionContract::build(invalid).readyForProduction());
    invalid = normal.contract.adapterResult;
    invalid.shapedRun.clusters.clear();
    assert(!HarfBuzzGlyphRunProductionContract::build(invalid).readyForProduction());
    invalid = normal.contract.adapterResult;
    invalid.shapedRun.clusters.front().sourceRange = {};
    assert(HarfBuzzGlyphRunProductionContract::build(invalid).warningIssueCount() > 0);

    const auto unavailable = HarfBuzzShapingTransactionResult::execute("abc", {}, {}, {}, options);
    assert(!unavailable.readyToPublish());
    assert(unavailable.state == HarfBuzzShapingTransactionState::Aborted);
    assert(unavailable.contract.adapterResult.usedFallback);
    assert(!unavailable.contract.hasFallbackRun);
    const auto fallbackDiff = HarfBuzzShapingTransactionResult::execute("abc", {}, {}, {}, options, true);
    assert(fallbackDiff.contract.hasFallbackRun);
    assert(fallbackDiff.contract.advanceDelta == 0);
    assert(fallbackDiff.contract.glyphCountDelta == 0);
}

static void testTextAndConfiguration() {
    const auto prepared = UnicodeTextPreparer::prepare("e\xCC\x81");
    assert(prepared.normalizedText == "\xC3\xA9");
    const auto map = UnicodePositionMap::build("A\xF0\x9F\x98\x80");
    assert(map.ready() && map.utf8Bytes == 5 && map.utf16Units == 3 && map.scalarCount == 2);
    assert(map.utf8OffsetForUtf16(2, TextOffsetAffinity::Leading) == 1);
    assert(map.utf8OffsetForUtf16(2, TextOffsetAffinity::Trailing) == 5);
    const auto runs = ScriptLanguageResolver::resolveRuns(InlineItem::textRun("abc\xE4\xB8\xAD"));
    assert(runs.size() == 2 && runs[0].language == "en" && runs[1].language == "zh-Hans");

    auto viewport = BlockViewport::build(200, 100, 80, 50, BlockOverflowMode::Scroll, BlockOverflowMode::Scroll, 500, -2);
    assert(viewport.offset.x == 120 && viewport.offset.y == 0);
    assert(viewport.horizontallyScrollable() && viewport.verticallyScrollable());
    const auto clipped = viewport.contentRectInViewport({100, 0, 60, 20});
    assert(clipped.x == 0 && clipped.width == 40);
    viewport.setOffset(std::numeric_limits<double>::infinity(), 500);
    assert(viewport.offset.x == 0 && viewport.offset.y == 50);

    MLBuildParam param;
    param.maxWidth = std::numeric_limits<double>::quiet_NaN();
    param.fontSize = 900;
    param.screenScale = -1;
    param.lineHeightMultiple = std::numeric_limits<double>::infinity();
    param.align = static_cast<Align>(-1);
    param.normalize();
    assert(param.maxWidth == 1 && param.fontSize == 512 && param.screenScale == 0.1);
    assert(param.lineHeightMultiple == 0.35 && param.align == Align::Natural);
}

int main(int argc, char** argv) {
    assert(argc == 2);
    testBuildAccessGuard();
    testResourceCache();
    testProductionContract(argv[1]);
    testTextAndConfiguration();
}
