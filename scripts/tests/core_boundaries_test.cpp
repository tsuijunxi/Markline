//
//  core_boundaries_test.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "MLBuildParam.h"
#include "CacheKeyFormatting.h"
#include "BuildAccessGuard.h"
#include "BlockViewport.h"
#include "ResourceSizeRegistry.h"
#include "HarfBuzzGlyphRunProduction.h"
#include "GlyphRunPaint.h"
#include "HarfBuzz.h"
#include "ScriptLanguageResolver.h"
#include "UnicodePositionMap.h"

#include <cassert>
#include <cmath>
#include <fstream>
#include <iterator>
#include <limits>
#include <iomanip>
#include <locale>
#include <sstream>
#include <thread>
#include <utility>

using namespace md;

static void testBuildAccessGuard() {
#if defined(DEBUG) && DEBUG
    constexpr bool diagnosticsEnabled = true;
#else
    constexpr bool diagnosticsEnabled = false;
#endif
    std::atomic_flag active = ATOMIC_FLAG_INIT;
    std::atomic_flag independent = ATOMIC_FLAG_INIT;
    const auto rejected = [&] {
        try { BuildAccessGuard nested(active, "test"); }
        catch (const std::logic_error&) { return true; }
        return false;
    };
    {
        BuildAccessGuard outer(active, "test");
        assert(rejected() == diagnosticsEnabled);
        bool concurrentRejected = false;
        std::thread other([&] {
            BuildAccessGuard separate(independent, "independent");
            concurrentRejected = rejected();
        });
        other.join();
        assert(concurrentRejected == diagnosticsEnabled);
        assert(rejected() == diagnosticsEnabled); // A failed acquisition must not release the outer operation.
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
    // A compact adapter result must preserve the full request's readiness and
    // source binding, including empty text/family and unavailable providers.
    for (const std::string text : {std::string("office"), std::string()}) {
        for (const std::string family : {std::string("fixture"), std::string()}) {
            for (bool available : {false, true}) {
                auto fontRequest = request;
                fontRequest.familyName = family;
                const auto source = available ? provider : HarfBuzzFontProvider{};
                const auto result = HarfBuzzShaperAdapter::shape(text, {}, fontRequest, source, options);
                const auto handle = HarfBuzzFontHandle::prepare(fontRequest, source ? source(fontRequest) : HarfBuzzFontBlob(), options.lifecycleOptions);
                const auto fullRequest = HarfBuzzShapingRequest::build(text, {}, handle, options.script, options.sourceRange);
                assert(result.attemptedRealShaper == (result.retainedFont.valid() && fullRequest.canShape()));
                assert(result.requestedSourceRange.start == options.sourceRange.start);
                assert(result.requestedSourceRange.end == options.sourceRange.end);
            }
        }
    }
    const auto normal = HarfBuzzGlyphRunProductionContract::shape("office", {}, request, provider, options);
    assert(normal.readyForProduction());
    assert(normal.adapterResult.productionTransactionCommitted);
#if defined(DEBUG) && DEBUG
    assert(normal.adapterResult.diagnostic == "real harfbuzz shaper used");
#endif
    const auto& metrics = normal.adapterResult.shapedRun.verticalMetrics;
    assert(metrics.source == VerticalMetricsSource::HarfBuzzFont);
    assert(metrics.ascent + metrics.descent > 0.0);
    assert(metrics.lineHeight >= metrics.ascent + metrics.descent);
    const auto parts = normal.adapterResult.shapedRun.splitInlineItem(InlineItem::textRun("office", {10, 16}));
    assert(!parts.empty());
    assert(parts.front().shapedText->verticalMetrics.ascent == metrics.ascent);
    assert(!normal.hasFallbackRun);
    assert(normal.fallbackRun.glyphs.empty());
    const auto diagnostic = HarfBuzzGlyphRunProductionContract::shape("office", {}, request, provider, options, true);
    assert(diagnostic.readyForProduction());
    assert(diagnostic.adapterResult.productionTransactionCommitted);
    assert(diagnostic.hasFallbackRun);
    assert(!diagnostic.fallbackRun.glyphs.empty());
    assert(normal.adapterResult.shapedRun.advanceX == diagnostic.adapterResult.shapedRun.advanceX);
    assert(normal.adapterResult.shapedRun.glyphs.size() == diagnostic.adapterResult.shapedRun.glyphs.size());

    std::string message(256, 'm');
    const auto copiedIssue = HarfBuzzGlyphRunIssue::create(HarfBuzzGlyphRunIssueKind::MissingGlyphMapping,
        IssueSeverity::Blocking, message, {10, 16});
    assert(copiedIssue.message == message && copiedIssue.message.data() != message.data());
    const auto* messageBuffer = message.data();
    const auto movedIssue = HarfBuzzGlyphRunIssue::create(HarfBuzzGlyphRunIssueKind::MissingGlyphMapping,
        IssueSeverity::Blocking, std::move(message), {10, 16});
    assert(movedIssue.message.data() == messageBuffer && movedIssue.message == copiedIssue.message);
    assert(movedIssue.kind == copiedIssue.kind && movedIssue.severity == copiedIssue.severity);
    assert(movedIssue.sourceRange.start == 10 && movedIssue.sourceRange.end == 16);

    // Validation owns transferred buffers, while lvalue callers keep independent data.
    auto owned = HarfBuzzShaperAdapter::shape("office", {}, request, provider, options);
    const auto expected = HarfBuzzGlyphRunProductionContract::build(owned);
    const auto* glyphBuffer = owned.shapedRun.glyphs.data();
    const auto* clusterBuffer = owned.shapedRun.clusters.data();
    auto transferred = HarfBuzzGlyphRunProductionContract::build(std::move(owned));
    assert(transferred.readyForProduction() == expected.readyForProduction());
    assert(transferred.adapterResult.shapedRun.glyphs.data() == glyphBuffer);
    assert(transferred.adapterResult.shapedRun.clusters.data() == clusterBuffer);
    assert(expected.adapterResult.shapedRun.glyphs.data() != glyphBuffer);
    assert(transferred.adapterResult.shapedRun.text == expected.adapterResult.shapedRun.text);
    assert(transferred.adapterResult.shapedRun.advanceX == expected.adapterResult.shapedRun.advanceX);
    assert(transferred.issues.size() == expected.issues.size());
    for (size_t i = 0; i < transferred.adapterResult.shapedRun.glyphs.size(); ++i) {
        const auto& actual = transferred.adapterResult.shapedRun.glyphs[i];
        const auto& before = expected.adapterResult.shapedRun.glyphs[i];
        assert(actual.glyphId == before.glyphId && actual.xOffset == before.xOffset && actual.yOffset == before.yOffset);
        assert(actual.xAdvance == before.xAdvance && actual.yAdvance == before.yAdvance);
        assert(actual.sourceRange.start == before.sourceRange.start && actual.sourceRange.end == before.sourceRange.end);
    }
    transferred.adapterResult.shapedRun.glyphs.front().sourceRange.start = -1;
    assert(expected.adapterResult.shapedRun.glyphs.front().sourceRange.start >= 0);

    auto invalid = normal.adapterResult;
    invalid.shapedRun.clusters.front().glyphEnd = invalid.shapedRun.glyphs.size() + 1;
    assert(!HarfBuzzGlyphRunProductionContract::build(invalid).readyForProduction());
    invalid = normal.adapterResult;
    invalid.shapedRun.glyphs.clear();
    assert(!HarfBuzzGlyphRunProductionContract::build(invalid).readyForProduction());
    invalid = normal.adapterResult;
    invalid.shapedRun.clusters.clear();
    assert(!HarfBuzzGlyphRunProductionContract::build(invalid).readyForProduction());
    invalid = normal.adapterResult;
    invalid.shapedRun.clusters.front().sourceRange = {};
    const auto missingSource = HarfBuzzGlyphRunProductionContract::build(invalid);
    assert(missingSource.readyForProduction());
#if defined(DEBUG) && DEBUG
    assert(missingSource.warningIssueCount() > 0);
#else
    assert(missingSource.warningIssueCount() == 0);
#endif
    auto zeroAdvance = normal.adapterResult;
    zeroAdvance.shapedRun.glyphs.front().xAdvance = 0.0;
    zeroAdvance.shapedRun.glyphs.front().yAdvance = 0.0;
    const auto checked = HarfBuzzGlyphRunProductionContract::build(zeroAdvance);
    assert(checked.readyForProduction());
    assert(checked.adapterResult.shapedRun.glyphs.front().xAdvance == 0.0);
#if defined(DEBUG) && DEBUG
    assert(checked.warningIssueCount() > 0);
#else
    assert(checked.warningIssueCount() == 0);
#endif

    const auto unavailable = HarfBuzzGlyphRunProductionContract::shape("abc", {}, {}, {}, options);
    assert(!unavailable.readyForProduction());
    assert(!unavailable.adapterResult.productionTransactionCommitted);
    assert(unavailable.blockingIssueCount() > 0);
    bool hasFailureExplanation = false;
    for (const auto& issue : unavailable.issues) {
        if (issue.kind != HarfBuzzGlyphRunIssueKind::RealShaperUnavailable) continue;
        hasFailureExplanation = true;
#if defined(DEBUG) && DEBUG
        assert(issue.message == unavailable.adapterResult.diagnostic);
#else
        assert(issue.message == "real HarfBuzz shaper did not produce this run");
#endif
    }
    assert(hasFailureExplanation);
    assert(unavailable.adapterResult.usedFallback);
    assert(!unavailable.hasFallbackRun);
    const auto fallbackDiff = HarfBuzzGlyphRunProductionContract::shape("abc", {}, {}, {}, options, true);
    assert(fallbackDiff.hasFallbackRun);
    assert(fallbackDiff.advanceDelta == 0);
    assert(fallbackDiff.glyphCountDelta == 0);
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

    for (const auto& entry : std::vector<std::pair<std::string, UnicodeScript>>{
        {u8"हिन्दी", UnicodeScript::Devanagari}, {u8"বাংলা", UnicodeScript::Bengali},
        {u8"தமிழ்", UnicodeScript::Tamil}, {u8"తెలుగు", UnicodeScript::Telugu}, {u8"മലയാളം", UnicodeScript::Malayalam},
        {u8"ภาษาไทย", UnicodeScript::Thai},
        {u8"1️⃣", UnicodeScript::Emoji}, {u8"#⃣", UnicodeScript::Emoji}, {u8"*️⃣", UnicodeScript::Emoji}}) {
        const auto resolved = ScriptLanguageResolver::resolveRuns(InlineItem::textRun(entry.first));
        assert(resolved.size() == 1 && resolved.front().script == entry.second);
        assert(resolved.front().textStart == 0 && resolved.front().textEnd == entry.first.size());
    }
    const auto digits = ScriptLanguageResolver::resolveRuns(InlineItem::textRun("abc 123"));
    assert(digits.size() == 1 && digits.front().script == UnicodeScript::Latin);
    const auto mixedKeycap = ScriptLanguageResolver::resolveRuns(InlineItem::textRun(u8"a1️⃣b"));
    assert(mixedKeycap.size() == 3 && mixedKeycap[1].script == UnicodeScript::Emoji);
    assert(mixedKeycap[1].textStart == 1 && mixedKeycap[1].textEnd == 8);

    for (const auto& emoji : std::vector<std::string>{u8"😀", u8"👨‍👩‍👧‍👦", u8"👍🏽", u8"1️⃣"}) {
        const auto item = InlineItem::textRun(emoji + ", flags");
        const auto split = ScriptLanguageResolver::resolveRuns(item);
        assert(split.size() == 3);
        assert(split[0].script == UnicodeScript::Emoji && split[0].textEnd == emoji.size());
        assert(split[1].script == UnicodeScript::Common);
        assert(split[1].textStart == emoji.size() && split[1].textEnd == emoji.size() + 2);
        assert(split[2].script == UnicodeScript::Latin);
    }
    const auto adjacentEmoji = ScriptLanguageResolver::resolveRuns(InlineItem::textRun(u8"😀 😀"));
    assert(adjacentEmoji.size() == 3 && adjacentEmoji[1].script == UnicodeScript::Common);
    const auto trailingEmoji = ScriptLanguageResolver::resolveRuns(InlineItem::textRun(u8"👍🏽, "));
    assert(trailingEmoji.size() == 2 && trailingEmoji.back().script == UnicodeScript::Common);
    const auto arabicPunctuation = ScriptLanguageResolver::resolveRuns(InlineItem::textRun(u8"العربية, "));
    assert(arabicPunctuation.size() == 1 && arabicPunctuation.front().script == UnicodeScript::Arabic);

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

static void assertSameShaping(const ShapedTextRun& a, const ShapedTextRun& b) {
    assert(a.text == b.text && a.direction == b.direction);
    assert(a.advanceX == b.advanceX && a.advanceY == b.advanceY);
    assert(a.glyphs.size() == b.glyphs.size() && a.clusters.size() == b.clusters.size());
    for (size_t i = 0; i < a.glyphs.size(); ++i) {
        const auto& x = a.glyphs[i]; const auto& y = b.glyphs[i];
        assert(x.glyphId == y.glyphId && x.notdefFallback == y.notdefFallback);
        assert(x.xAdvance == y.xAdvance && x.yAdvance == y.yAdvance);
        assert(x.xOffset == y.xOffset && x.yOffset == y.yOffset);
        assert(x.sourceRange.start == y.sourceRange.start && x.sourceRange.end == y.sourceRange.end);
    }
    for (size_t i = 0; i < a.clusters.size(); ++i) {
        const auto& x = a.clusters[i]; const auto& y = b.clusters[i];
        assert(x.textStart == y.textStart && x.textEnd == y.textEnd);
        assert(x.glyphStart == y.glyphStart && x.glyphEnd == y.glyphEnd);
        assert(x.sourceRange.start == y.sourceRange.start && x.sourceRange.end == y.sourceRange.end);
    }
    const auto& x = a.verticalMetrics; const auto& y = b.verticalMetrics;
    assert(x.ascent == y.ascent && x.descent == y.descent && x.leading == y.leading);
    assert(x.lineGap == y.lineGap && x.baseline == y.baseline && x.lineHeight == y.lineHeight && x.source == y.source);
}

static void testRetainedFontFace(const char* fontPath) {
    std::ifstream font(fontPath, std::ios::binary);
    auto bytes = std::make_shared<const std::vector<uint8_t>>(std::istreambuf_iterator<char>(font), std::istreambuf_iterator<char>());
    assert(!bytes->empty());
    const std::vector<uint8_t> originalBytes = *bytes;
    std::weak_ptr<const std::vector<uint8_t>> lifetime = bytes;
    auto face = adapters::makeHarfBuzzFace(bytes, 0);
    assert(face);
    HarfBuzzFontBlob blob;
    blob.familyName = "fixture"; blob.unitsPerEm = 2048;
    blob.sharedData = bytes; blob.face = face;
    HarfBuzzFontRequest request;
    request.familyName = "fixture";
    auto ownedBlob = HarfBuzzFontBlob::fromBytes("fixture", 0, 2048, originalBytes);
    const auto* ownedBytes = ownedBlob.data.data();
    const auto copiedHandle = HarfBuzzFontHandle::prepare(request, ownedBlob);
    assert(copiedHandle.blob.data == ownedBlob.data && copiedHandle.blob.data.data() != ownedBytes);
    const auto movedHandle = HarfBuzzFontHandle::prepare(request, std::move(ownedBlob));
    assert(movedHandle.blob.data.data() == ownedBytes && movedHandle.blob.data == originalBytes);
    assert(movedHandle.valid() && movedHandle.cacheKey == copiedHandle.cacheKey);
    auto handle = HarfBuzzFontHandle::prepare(request, blob);
    // The blob and retained handle keep bytes alive after the caller releases them.
    bytes.reset(); blob = {}; face.reset();
    assert(!lifetime.expired());

    const std::string texts[] = {"office AV e\xCC\x81", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9"};
    auto check = [&](int mode) {
        const auto& text = texts[mode % 2];
        TextShaperOptions options;
        options.fontSize = 11 + mode * 3;
        options.direction = mode % 2 ? TextDirection::RightToLeft : TextDirection::LeftToRight;
        options.language = mode % 2 ? "ar" : "en";
        const std::string script = mode % 2 ? "Arab" : "Latn";
        options.features.push_back({"liga", mode % 3 != 0});
        if (mode >= 4) options.horizontalAdvances = std::make_shared<const std::vector<double>>(65536, 7.25 + mode);
        const SourceRange range{100 + mode, 100 + mode + static_cast<int>(text.size())};
        const auto expected = HarfBuzzTextShaper::shapeFontFace(text, originalBytes.data(), originalBytes.size(), 0, options, script, range);
        assert(!expected.empty());
        const auto actual = HarfBuzzTextShaper::shapeFontFace(text, handle, options, script, range);
        assertSameShaping(expected, actual);
        return actual;
    };
    for (int mode = 0; mode < 8; ++mode) check(mode);
    // Shared immutable face, private font/buffer/scales/feature arrays per worker.
    // Start with a new face so first-use table/plan preparation also races.
    handle.blob.face = adapters::makeHarfBuzzFace(handle.blob.sharedData, 0);
    std::vector<std::thread> workers;
    for (int mode = 0; mode < 8; ++mode) workers.emplace_back([&, mode] {
        for (int n = 0; n < 50; ++n) check(mode);
    });
    for (auto& worker : workers) worker.join();

    // A public blob can change backing/index after obtaining a face: use raw shaping.
    auto changed = handle;
    changed.blob.sharedData = std::make_shared<const std::vector<uint8_t>>(originalBytes);
    TextShaperOptions options;
    const auto raw = HarfBuzzTextShaper::shapeFontFace("office", originalBytes.data(), originalBytes.size(), 0, options);
    assertSameShaping(raw, HarfBuzzTextShaper::shapeFontFace("office", changed, options));
    changed = handle;
    changed.options.faceIndex = 1;
    assertSameShaping(HarfBuzzTextShaper::shapeFontFace("office", originalBytes.data(), originalBytes.size(), 1, options),
                     HarfBuzzTextShaper::shapeFontFace("office", changed, options));
    changed = {};
    handle.blob.sharedData.reset();
    assert(!lifetime.expired()); // The immutable face itself owns its original bytes.
    assertSameShaping(raw, HarfBuzzTextShaper::shapeFontFace("office", lifetime.lock()->data(), originalBytes.size(), 0, options));
    handle = {};
    assert(lifetime.expired());
    assert(!adapters::makeHarfBuzzFace(nullptr, 0));
    assert(!adapters::makeHarfBuzzFace(std::make_shared<const std::vector<uint8_t>>(), 0));
}


// Cache identity must distinguish adjacent font-instance values and ignore locale.
static void testCacheKeyFormatting() {
    for (const std::string value : {std::string(), std::string("a\\\"|:b"), std::string("a\0b", 3)}) {
        std::ostringstream expected;
        expected << std::quoted(value);
        std::string actual;
        cachekey::appendQuoted(actual, value);
        assert(actual == expected.str());
    }
    std::string allBytes;
    for (int byte = 0; byte < 256; ++byte) allBytes.push_back(static_cast<char>(byte));
    std::ostringstream expected;
    expected << std::quoted(allBytes);
    std::string actual;
    cachekey::appendQuoted(actual, allBytes);
    assert(actual == expected.str());

    const double values[] = {0.0, -0.0, 1.0, std::nextafter(1.0, 2.0),
        std::numeric_limits<double>::denorm_min(), std::numeric_limits<double>::min(),
        std::numeric_limits<double>::max(), std::numeric_limits<double>::infinity(),
        -std::numeric_limits<double>::infinity()};
    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        std::string key;
        cachekey::appendDouble(key, values[i]);
        assert(key.size() == 17);
        for (size_t j = 0; j < i; ++j) {
            std::string other;
            cachekey::appendDouble(other, values[j]);
            assert(key != other);
        }
    }

    HarfBuzzFontRequest first, second;
    first.familyName = "A|style=0|size=10|lang=B";
    first.language = "C";
    second.familyName = "A";
    second.language = "B|style=0|size=10|lang=C";
    const auto fixture = HarfBuzzFontBlob::fromBytes("fixture", 0, 1000, {1, 2, 3});
    assert(HarfBuzzFontHandle::prepare(first, fixture).cacheKey != HarfBuzzFontHandle::prepare(second, fixture).cacheKey);
    first = second;
    first.familyName = std::string("font\0tail", 9);
    second.familyName = "font";
    assert(HarfBuzzFontHandle::prepare(first, fixture).cacheKey != HarfBuzzFontHandle::prepare(second, fixture).cacheKey);
    TextShaperOptions oneFeature, twoFeatures;
    oneFeature.features = {{"liga=1@0:0,kern", true, 0, 1}};
    twoFeatures.features = {{"liga", true, 0, 0}, {"kern", true, 0, 1}};
    assert(oneFeature.featurePolicyKey() != twoFeatures.featurePolicyKey());

    HarfBuzzFontRequest request;
    request.familyName = "test font";
    request.fontSize = 16;
    HarfBuzzFontBlob blob = HarfBuzzFontBlob::fromBytes("test font", 0, 1000, {1, 2, 3});
    HarfBuzzFontLifecycleOptions options;
    options.variations = {{"wght", 400.0}};
    const auto original = HarfBuzzFontHandle::prepare(request, blob, options).cacheKey;
    auto changed = options;
    changed.variations[0].value = std::nextafter(400.0, 401.0);
    assert(original != HarfBuzzFontHandle::prepare(request, blob, changed).cacheKey);
    blob.variations = std::make_shared<const std::vector<FontVariationAxis>>(options.variations);
    const auto instance = HarfBuzzFontHandle::prepare(request, blob, options).cacheKey;
    blob.variations = std::make_shared<const std::vector<FontVariationAxis>>(changed.variations);
    assert(instance != HarfBuzzFontHandle::prepare(request, blob, options).cacheKey);
    const auto tracked = HarfBuzzFontHandle::prepare(request, blob, options).cacheKey;
    blob.applyFontTracking = false;
    assert(tracked != HarfBuzzFontHandle::prepare(request, blob, options).cacheKey);

    struct GroupedNumbers : std::numpunct<char> {
        char do_decimal_point() const override { return ','; }
        char do_thousands_sep() const override { return '.'; }
        std::string do_grouping() const override { return "\3"; }
    };
    const auto before = HarfBuzzFontHandle::prepare(request, blob, options).cacheKey;
    const auto fingerprint = HarfBuzzShapingRequest::computeFontBlobFingerprint(blob);
    const auto previous = std::locale::global(std::locale(std::locale::classic(), new GroupedNumbers));
    assert(before == HarfBuzzFontHandle::prepare(request, blob, options).cacheKey);
    assert(fingerprint == HarfBuzzShapingRequest::computeFontBlobFingerprint(blob));
    std::locale::global(previous);
}

static void testSingleScalarMappingWithoutTemporaryDecode() {
    for (int32_t scalar = 0; scalar <= 0x10ffff; ++scalar) {
        if (scalar >= 0xd800 && scalar <= 0xdfff) continue;
        const auto text = encodeUtf8(scalar);
        const auto result = TextClusterMapping::single(text, {17, 23}, 2);
        assert(singleScalarUtf16Length(text) == (scalar > 0xffff ? 2 : 1));
        assert(result.utf8End == text.size() && result.utf16End == size_t(scalar > 0xffff ? 2 : 1));
        assert(result.scalarEnd == 1 && result.graphemeEnd == 1 && result.glyphEnd == 2);
        assert(result.sourceRange.start == 17 && result.sourceRange.end == 23);
    }
    const std::vector<std::string> complex = {"", "ab", std::string("a\0b", 3), u8"e\u0301", u8"👩‍💻", u8"🇨🇳", u8"क्ष", std::string("\xff",1), std::string("\xc0\x80",2), std::string("\xed\xa0\x80",3), std::string("\xf4\x90\x80\x80",4), std::string("\xf0\x9f",2)};
    for (const auto& text : complex) {
        assert(singleScalarUtf16Length(text) == 0);
        const auto result = TextClusterMapping::single(text, {17, 23}, 2);
        const auto expected = UnicodePositionMap::build(text).platformRangeForUtf8({0, int(text.size())});
        assert(result.utf16End == expected.iosUtf16End && result.scalarEnd == expected.scalarEnd && result.graphemeEnd == expected.graphemeEnd);
    }
}

static void testCompactClusterIndices() {
    static_assert(sizeof(TextCluster) == 24, "compact shaping cluster");
    static_assert(sizeof(GlyphPaintCluster) == 24, "compact paint cluster");
    const auto max = std::numeric_limits<uint32_t>::max();
    assert(checkedClusterIndex(max) == max);
    assert(checkedClusterIndexAdd(max - 1, 1) == max);
    bool overflow = false;
    try { checkedClusterIndexAdd(max, 1); } catch (const std::length_error&) { overflow = true; }
    assert(overflow);
    if (sizeof(size_t) > sizeof(uint32_t)) {
        overflow = false;
        try { TextCluster cluster(0, size_t(max) + 1, 0, 1); (void)cluster; }
        catch (const std::length_error&) { overflow = true; }
        assert(overflow);
        overflow = false;
        try { GlyphPaintCluster cluster(0, 1, 0, size_t(max) + 1); (void)cluster; }
        catch (const std::length_error&) { overflow = true; }
        assert(overflow);
    }
    GlyphRunPaintContract left, right;
    left.textPaint.text = right.textPaint.text = "a";
    left.glyphs.resize(1); right.glyphs.resize(1);
    left.clusters.push_back({0, 1, 0, 1});
    right.clusters.push_back({0, 1, 0, max});
    overflow = false;
    try { left.append(right); } catch (const std::length_error&) { overflow = true; }
    assert(overflow && left.textPaint.text == "a" && left.glyphs.size() == 1 && left.clusters.size() == 1);
    right.clusters.front().glyphEnd = 1;
    left.append(right);
    assert(left.textPaint.text == "aa" && left.glyphs.size() == 2);
    assert(left.clusters.back().glyphStart == 1 && left.clusters.back().glyphEnd == 2);
    assert(left.clusters.back().utf8Start == 1 && left.clusters.back().utf8End == 2);
}

int main(int argc, char** argv) {
    assert(argc == 2);
    testCompactClusterIndices();
    testSingleScalarMappingWithoutTemporaryDecode();
    testCacheKeyFormatting();
    testBuildAccessGuard();
    testResourceCache();
    testProductionContract(argv[1]);
    testRetainedFontFace(argv[1]);
    testTextAndConfiguration();
}
