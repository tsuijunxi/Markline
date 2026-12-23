//
//  android_missing_glyph_test.cpp
//  Markline
//
//  Created by tsuijunxi on 11/12/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidFontRunProvider.h"
#include "AndroidParagraphTextRuntimeAdapter.h"
#include "AndroidTypefaceBlobBridge.h"
#include "GlyphRunPaint.h"
#include "HarfBuzzTextShaper.h"
#include "Font.h"
#include "hb.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <sstream>
#include <utility>

void testAndroidRetainedFont(const std::vector<uint8_t>& bytes);
void testUnicodePositionLookup();
void testAndroidBoldSynthesis(const std::vector<uint8_t>& bytes);
void testAndroidAdapterMove() {
    using namespace md;
    const std::string family = "adapter-test-family-" + std::string(80, 'f');
    const std::string fontID = "adapter-test-font-" + std::string(80, 'i');
    const std::string diagnostic = "adapter-test-diagnostic-" + std::string(80, 'd');
    AndroidFontRunProviderResult input;
    auto item = InlineItem::textRun("ab", {10, 12});
    item.textSourceRanges = {{10, 11}, {11, 12}};
    input.rangesContinuous = input.allScalarsMapped = input.allRunsShaped = input.ready = true;
    AndroidFontShapingRun run;
    run.textEnd = 2;
    run.sourceRange = {10, 12};
    run.font.stableFontId = fontID;
    run.font.request.familyName = family;
    run.font.request.fontSize = 14;
    run.shaping.stableFontId = run.font.stableFontId;
    run.shaping.diagnostic = diagnostic;
    run.shaping.storage = FontData::fromVector(std::make_shared<const std::vector<uint8_t>>(1, 0));
    run.shaping.usedSharedStorage = run.shaping.usedRealShaper = true;
    run.shaping.shapedRun = FallbackTextShaper().shape(item, TextShaperOptions());
    input.runs.push_back(std::move(run));
    const auto* glyphs = input.runs.front().shaping.shapedRun.glyphs.data();
    const auto* clusters = input.runs.front().shaping.shapedRun.clusters.data();
    const auto* sourceMap = item.textSourceRanges.data();
    const auto* familyBuffer = input.runs.front().font.request.familyName.data();
    const auto* fontIDBuffer = input.runs.front().font.stableFontId.data();
#if defined(DEBUG) && DEBUG
    const auto* diagnosticBuffer = input.runs.front().shaping.diagnostic.data();
#endif
    const auto borrowed = AndroidParagraphTextRuntimeAdapter::adapt(item, input);
    assert(borrowed.ready && input.runs.front().shaping.ready());
    assert(input.runs.front().font.request.familyName == family && input.runs.front().font.stableFontId == fontID);
    assert(input.runs.front().shaping.diagnostic == diagnostic);
    assert(borrowed.runs.front().font.familyName == family && borrowed.runs.front().font.familyName.data() != familyBuffer);
    assert(borrowed.runs.front().stableFontId() == fontID && borrowed.runs.front().stableFontId().data() != fontIDBuffer);
#if defined(DEBUG) && DEBUG
    assert(borrowed.runs.front().shapingResult().diagnostic == diagnostic && borrowed.runs.front().shapingResult().diagnostic.data() != diagnosticBuffer);
#endif
    assert(borrowed.runs.front().shapingResult().shapedRun.glyphs.data() != glyphs);
    const auto moved = AndroidParagraphTextRuntimeAdapter::adapt(item, std::move(input));
    assert(moved.ready && moved.committedShapingTransactionCount == 1);
    assert(item.text == "ab" && item.textSourceRanges.data() == sourceMap);
    item.text.clear(); item.textSourceRanges.clear();
    const auto& shaped = moved.runs.front().shapingResult().shapedRun;
    assert(shaped.text == "ab");
    assert(shaped.glyphs.data() == glyphs && shaped.clusters.data() == clusters);
    assert(shaped.glyphs.size() == 2 && moved.runs.front().glyphSourceRange(0).start == 10);
    assert(moved.runs.front().font.familyName == family && moved.runs.front().font.familyName.data() == familyBuffer);
    assert(moved.runs.front().stableFontId() == fontID && moved.runs.front().stableFontId().data() == fontIDBuffer);
#if defined(DEBUG) && DEBUG
    assert(moved.runs.front().shapingResult().diagnostic == diagnostic && moved.runs.front().shapingResult().diagnostic.data() == diagnosticBuffer);
#endif
    std::cout << "Android bridge moves glyph/cluster buffers and owns source mappings independently of caller input\n";
}


namespace {
uint16_t u16(const std::vector<uint8_t>& bytes, size_t offset) {
    assert(offset + 2 <= bytes.size());
    return (static_cast<uint16_t>(bytes[offset]) << 8) | bytes[offset + 1];
}
uint32_t u32(const std::vector<uint8_t>& bytes, size_t offset) {
    assert(offset + 4 <= bytes.size());
    return (static_cast<uint32_t>(bytes[offset]) << 24) | (static_cast<uint32_t>(bytes[offset + 1]) << 16) |
        (static_cast<uint32_t>(bytes[offset + 2]) << 8) | bytes[offset + 3];
}
void put16(std::vector<uint8_t>& bytes, size_t offset, uint16_t value) {
    assert(offset + 2 <= bytes.size());
    bytes[offset] = static_cast<uint8_t>(value >> 8);
    bytes[offset + 1] = static_cast<uint8_t>(value);
}
void put32(std::vector<uint8_t>& bytes, size_t offset, uint32_t value) {
    assert(offset + 4 <= bytes.size());
    put16(bytes, offset, static_cast<uint16_t>(value >> 16));
    put16(bytes, offset + 2, static_cast<uint16_t>(value));
}
size_t tableRecord(const std::vector<uint8_t>& bytes, const std::string& tag) {
    for (uint16_t i = 0; i < u16(bytes, 4); ++i) {
        const size_t offset = 12 + 16 * i;
        if (std::equal(tag.begin(), tag.end(), bytes.begin() + offset)) return offset;
    }
    assert(false && "test font is missing a required table");
    return 0;
}

bool checkSystemFontFamilies(const std::string& directory) {
    using namespace md;
    AndroidAssetFontProviderRuntime runtime([&directory](const std::string& name) {
        std::ifstream file(directory + "/" + name, std::ios::binary);
        return std::vector<uint8_t>((std::istreambuf_iterator<char>(file)), {});
    });
    auto catalog = std::make_shared<AndroidFontFamilyCatalog>();
    auto fonts = std::make_shared<std::unordered_map<std::string, AndroidOwnedFontBlob>>();
    auto add = [&](const std::string& family, const std::string& filename, int weight, bool italic, bool primary,
                   const std::vector<std::string>& scripts, const std::vector<std::string>& locales) {
        AndroidTypefaceBlobRequest request;
        request.familyName = family;
        request.typefaceName = family;
        request.assetPath = filename;
        request.weight = weight;
        request.italic = italic;
        const auto font = runtime.load(request);
        assert(font.ready());
        assert(catalog->registerFace(makeAndroidFontCatalogFace(font, scripts, locales, primary)));
        (*fonts)[font.stableFontId] = font;
    };
    add("Roboto", "Roboto-Regular.ttf", 400, false, true, {"Latn"}, {"en"});
    add("monospace", "DroidSansMono.ttf", 400, false, false, {"Latn"}, {"en"});
    add("Source Sans Pro", "SourceSansPro-Regular.ttf", 400, false, false, {"Latn"}, {"en"});
    add("Source Sans Pro", "SourceSansPro-Bold.ttf", 700, false, false, {"Latn"}, {"en"});
    add("Source Sans Pro", "SourceSansPro-Italic.ttf", 400, true, false, {"Latn"}, {"en"});
    add("Source Sans Pro", "SourceSansPro-BoldItalic.ttf", 700, true, false, {"Latn"}, {"en"});
    add("Noto Sans CJK", "NotoSansCJK-Regular.ttc", 400, false, false, {"Hani", "Hira", "Kana", "Hang"}, {"zh", "ja", "ko"});
    auto resolver = std::make_shared<AndroidFontFallbackResolver>(catalog, fonts, runtime);
    AndroidFontRunProvider provider(resolver);
    const std::vector<std::string> aliases = {"sans", "sans-serif", "System", " SaNs-SeRiF "};
    bool passed = true;
    for (const auto& family : std::vector<std::string>{"sans", "sans-serif", "System", " SaNs-SeRiF ", "monospace"}) {
        for (int style = 0; style < 4; ++style) {
            AndroidFontCatalogRequest request;
            request.preferredFamilies = {family};
            request.weight = (style & 2) ? 700 : 400;
            request.italic = (style & 1) != 0;
            TextShaperOptions options;
            options.fontName = family;
            options.fontSize = 16;
            options.fontStyle = ((style & 2) ? Font::BOLD : 0) | ((style & 1) ? Font::ITALIC : 0);
            InlineItem item;
            item.type = InlineItemType::TextRun;
            item.text = "iiii WWWW The afternoon proof";
            item.sourceRange = {0, static_cast<int>(item.text.size())};
            const auto result = provider.build(item, request, options);
            const std::string expected = family == "monospace" ? "DroidSansMono.ttf" :
                style == 0 ? "Roboto-Regular.ttf" : style == 1 ? "SourceSansPro-Italic.ttf" :
                style == 2 ? "SourceSansPro-Bold.ttf" : "SourceSansPro-BoldItalic.ttf";
            bool correct = result.ready && !result.runs.empty();
            for (const auto& run : result.runs) correct = correct && run.font.request.assetPath == expected;
            const std::string selected = result.runs.empty() ? "none" : result.runs.front().font.request.assetPath;
            std::cout << "font-family alias=" << family << " weight=" << request.weight << " italic=" << request.italic
                << " selected=" << selected << " expected=" << expected << " ready=" << result.ready << " ok=" << correct << '\n';
            passed = passed && correct;
        }
    }
    AndroidFontFamilyCatalog custom;
    for (const auto& entry : std::vector<std::pair<std::string, int>>{{"Zeta Sans", 400}, {"Zeta Sans", 700}, {"monospace", 400}}) {
        AndroidFontCatalogFace face;
        face.logicalFamily = entry.first;
        face.assetPath = entry.first + std::to_string(entry.second);
        face.stableFontId = face.assetPath;
        face.weight = entry.second;
        face.defaultSans = entry.first == "Zeta Sans" && entry.second == 400;
        face.scripts = {"Latn"}; face.locales = {"en"};
        assert(custom.registerFace(face));
    }
    for (const auto& family : aliases) for (int weight : {400, 700}) {
        AndroidFontCatalogRequest request;
        request.preferredFamilies = {family}; request.script = "Latn"; request.locale = "en"; request.weight = weight;
        const auto ranked = custom.resolve(request);
        const bool correct = ranked.ready() && ranked.candidates.front().face.logicalFamily == "zeta sans" &&
            ranked.candidates.front().face.weight == weight;
        std::cout << "custom-default alias=" << family << " weight=" << weight << " ok=" << correct << '\n';
        passed = passed && correct;
    }
    if (const char* path = std::getenv("MARKLINE_LATIN_CORPUS")) {
        std::ifstream file(path);
        const std::string markdown((std::istreambuf_iterator<char>(file)), {});
        const size_t begin = markdown.find("The old print shop");
        assert(begin != std::string::npos);
        const size_t end = markdown.find("\n\n", begin);
        assert(end != std::string::npos);
        InlineItem item;
        item.type = InlineItemType::TextRun; item.text = markdown.substr(begin, end - begin);
        item.sourceRange = {static_cast<int>(begin), static_cast<int>(end)};
        AndroidFontCatalogRequest request; request.preferredFamilies = {"sans"};
        TextShaperOptions options; options.fontSize = 16; options.fontName = "sans";
        const auto result = provider.build(item, request, options);
        std::map<std::string, size_t> sourceBytes;
        for (const auto& run : result.runs) sourceBytes[run.font.request.assetPath] += run.textEnd - run.textStart;
        for (const auto& entry : sourceBytes) std::cout << "latin-first-paragraph source=" << entry.first << " bytes=" << entry.second << '\n';
        passed = passed && result.ready && sourceBytes.size() == 1 && sourceBytes.begin()->first == "Roboto-Regular.ttf";
    }
    AndroidFontCatalogRequest cjk;
    cjk.preferredFamilies = {"sans"};
    InlineItem title; title.type = InlineItemType::TextRun;
    title.text = "运河沿岸的三种笔记"; title.sourceRange = {0, static_cast<int>(title.text.size())};
    TextShaperOptions options; options.fontSize = 16;
    const auto regular = provider.build(title, cjk, options);
    cjk.weight = 700; options.fontStyle = Font::BOLD;
    const auto bold = provider.build(title, cjk, options);
    assert(regular.ready && bold.ready && regular.runs.size() == 1 && bold.runs.size() == 1);
    const auto& a = regular.runs.front(); const auto& b = bold.runs.front();
    bool identical = a.font.stableFontId == b.font.stableFontId && a.shaping.shapedRun.glyphs.size() == b.shaping.shapedRun.glyphs.size();
    for (size_t i = 0; identical && i < a.shaping.shapedRun.glyphs.size(); ++i) {
        identical = a.shaping.shapedRun.glyphs[i].glyphId == b.shaping.shapedRun.glyphs[i].glyphId &&
            a.shaping.shapedRun.glyphs[i].xAdvance == b.shaping.shapedRun.glyphs[i].xAdvance;
    }
    std::cout << "cjk-style source=" << b.font.request.assetPath << " requestedWeight=700 actualWeight=" << b.font.request.weight
        << " sameFaceGlyphsAdvances=" << identical << '\n';
    return passed;
}

bool rejectDamagedFonts(const std::vector<uint8_t>& original) {
    using namespace md;
    const size_t cmapRecord = tableRecord(original, "cmap");
    const size_t cmap = u32(original, cmapRecord + 8);
    const size_t maxpRecord = tableRecord(original, "maxp");
    const size_t maxp = u32(original, maxpRecord + 8);
    std::vector<std::pair<std::string, std::vector<uint8_t>>> cases;
    auto add = [&](const std::string& name, const std::function<void(std::vector<uint8_t>&)>& mutate) {
        auto bytes = original;
        mutate(bytes);
        cases.emplace_back(name, std::move(bytes));
    };
    add("cmap-missing", [&](auto& b) { b[cmapRecord] = 'x'; });
    add("cmap-truncated", [&](auto& b) { put32(b, cmapRecord + 12, 4); });
    add("cmap-unsupported-formats", [&](auto& b) {
        for (uint16_t i = 0; i < u16(original, cmap + 2); ++i) {
            put16(b, cmap + u32(original, cmap + 4 + i * 8 + 4), 0xffff);
        }
    });
    add("cmap-invalid-subtable-offsets", [&](auto& b) {
        for (uint16_t i = 0; i < u16(original, cmap + 2); ++i) {
            put32(b, cmap + 4 + i * 8 + 4, 0xfffffff0);
        }
    });
    add("maxp-missing", [&](auto& b) { b[maxpRecord] = 'x'; });
    add("maxp-zero-glyphs", [&](auto& b) { put16(b, maxp + 4, 0); });
    add("maxp-truncated", [&](auto& b) { put32(b, maxpRecord + 12, 4); });
    add("maxp-invalid-version", [&](auto& b) { put32(b, maxp, 0xffff0000); });
    add("maxp-unsupported-minor-version", [&](auto& b) { put32(b, maxp, 0x00010001); });
    add("maxp-positive-but-too-small", [&](auto& b) { put16(b, maxp + 4, 1); });
    add("head-only-face", [&](auto& b) {
        const size_t headRecord = tableRecord(original, "head");
        std::copy_n(original.begin() + headRecord, 16, b.begin() + 12);
        put16(b, 4, 1);
    });

    bool allRejected = true;
    for (const auto& entry : cases) {
        const auto& bytes = entry.second;
        AndroidAssetFontProviderRuntime runtime([&bytes](const std::string&) { return bytes; });
        AndroidTypefaceBlobRequest request;
        request.familyName = "Damaged only font";
        request.typefaceName = request.familyName;
        request.assetPath = "damaged.ttf";
        const auto loaded = runtime.load(request);
        auto catalog = std::make_shared<AndroidFontFamilyCatalog>();
        AndroidFontCatalogFace face;
        face.logicalFamily = request.familyName;
        face.assetPath = request.assetPath;
        face.stableFontId = loaded.stableFontId;
        face.defaultSans = true;
        assert(catalog->registerFace(face));
        auto fonts = std::make_shared<std::unordered_map<std::string, AndroidOwnedFontBlob>>();
        (*fonts)[face.stableFontId] = loaded;
        auto resolver = std::make_shared<AndroidFontFallbackResolver>(catalog, fonts, runtime);
        AndroidFontCatalogRequest query;
        query.preferredFamilies = {request.familyName};
        const auto resolution = resolver->resolve(query, 'A');
        TextShaperOptions options;
        options.fontSize = 16;
        const auto raw = HarfBuzzTextShaper::shapeFontFace("A", bytes.data(), bytes.size(), 0, options);
        hb_blob_t* blob = hb_blob_create(reinterpret_cast<const char*>(bytes.data()),
            static_cast<unsigned int>(bytes.size()), HB_MEMORY_MODE_READONLY, nullptr, nullptr);
        hb_face_t* hbFace = hb_face_create(blob, 0);
        const auto count = hb_face_get_glyph_count(hbFace);
        hb_face_destroy(hbFace);
        hb_blob_destroy(blob);
        InlineItem item;
        item.type = InlineItemType::TextRun;
        item.text = "A";
        item.sourceRange = {0, 1};
        const auto result = AndroidFontRunProvider(resolver).build(item, query, options);
        std::cout << entry.first << ": loaded=" << loaded.ready() << " hbGlyphCount=" << count
            << " coversA=" << runtime.covers(loaded, 'A') << " rawShapedGlyphs=" << raw.glyphs.size()
            << " rawGlyphZero=" << (!raw.glyphs.empty() && raw.glyphs.front().glyphId == 0)
            << " notdefFallback=" << resolution.usedNotdefFallback << " providerReady=" << result.ready
            << " cached=" << runtime.cachedFontCount() << " diagnostic=" << loaded.diagnostic() << '\n';
        const bool rejected = !loaded.ready() && runtime.cachedFontCount() == 0 && !resolution.ready() &&
            !resolution.usedNotdefFallback && resolution.failureKind == AndroidFontFallbackFailureKind::AssetLoadFailed &&
            !result.ready && result.failureKind == AndroidFontRunFailureKind::AssetLoadFailed && result.missingGlyphCount == 0;
        allRejected = allRejected && rejected;
    }
    return allRejected;
}
}

int main(int argc, char** argv) {
    using namespace md;
    assert(argc == 2);
    std::ifstream input(argv[1], std::ios::binary);
    const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(input)), {});
    assert(!bytes.empty());
    testAndroidRetainedFont(bytes);
    testUnicodePositionLookup();
    testAndroidBoldSynthesis(bytes);
    testAndroidAdapterMove();
    if (std::getenv("MARKLINE_FONT_FAMILY_REPORT")) {
        const char* directory = std::getenv("MARKLINE_SYSTEM_FONT_DIR");
        assert(directory);
        return checkSystemFontFamilies(directory) ? 0 : 2;
    }
    if (std::getenv("MARKLINE_COVERAGE_PROBE")) return rejectDamagedFonts(bytes) ? 0 : 2;
    AndroidAssetFontProviderRuntime runtime([&bytes](const std::string& path) {
        return path == "fixture.ttf" ? bytes : std::vector<uint8_t>();
    });
    AndroidTypefaceBlobRequest request;
    request.familyName = "Test text";
    request.typefaceName = request.familyName;
    request.assetPath = "fixture.ttf";
    auto font = runtime.load(request);
    assert(font.ready());
    auto catalog = std::make_shared<AndroidFontFamilyCatalog>();
    assert(catalog->registerFace(makeAndroidFontCatalogFace(font, {"Latn"}, {"en"}, true)));
    auto fonts = std::make_shared<std::unordered_map<std::string, AndroidOwnedFontBlob>>();
    (*fonts)[font.stableFontId] = font;
    auto resolver = std::make_shared<AndroidFontFallbackResolver>(catalog, fonts, runtime);
    AndroidFontCatalogRequest query;
    query.preferredFamilies = {"Test text"};
    const int32_t missingScalar = 0x10fffd;
    assert(!runtime.covers(font, missingScalar));
    const auto absent = resolver->resolve(query, missingScalar);
    assert(absent.ready() && absent.usedNotdefFallback);
    assert(absent.failureKind == AndroidFontFallbackFailureKind::None);
    assert(absent.selectedFont().stableFontId == font.stableFontId);
    auto copiedResolution = absent;
    auto movedResolution = std::move(copiedResolution);
    copiedResolution.attempts.clear();
    assert(movedResolution.ready() && movedResolution.usedNotdefFallback);
    assert(movedResolution.selectedFont().stableFontId == font.stableFontId);
    assert(&movedResolution.selectedFont() != &absent.selectedFont());
    assert(&movedResolution.selectedFont() == &movedResolution.attempts[movedResolution.selectedAttempt].font);
    const auto present = resolver->resolve(query, 'A');
    assert(present.ready() && !present.usedNotdefFallback);
    assert(!resolver->resolve(query, 0xd800).ready());
    assert(resolver->resolve(query, 0x110000).failureKind == AndroidFontFallbackFailureKind::InvalidScalar);

    AndroidFontRunProvider provider(resolver);
    TextShaperOptions options;
    options.fontSize = 16;
    InlineItem item;
    item.type = InlineItemType::TextRun;
    item.text = "A\xf4\x8f\xbf\xbd" "B";
    item.sourceRange = {100, 106};
    const auto result = provider.build(item, query, options);
    assert(result.ready && result.rangesContinuous && result.allScalarsMapped);
    assert(!result.allScalarsCovered && result.missingGlyphCount == 1);
    assert(result.runs.size() == 3);
    const auto& missing = result.runs[1];
    assert(missing.sourceRange.start == 101 && missing.sourceRange.end == 105);
    assert(missing.shaping.shapedRun.text == "\xf4\x8f\xbf\xbd");
    assert(missing.shaping.shapedRun.advanceX > 0);
    assert(missing.shaping.shapedRun.glyphs.front().glyphId == 0);
    assert(missing.shaping.shapedRun.glyphs.front().notdefFallback);
    const auto contract = GlyphRunPaintContract::build(missing.shaping.shapedRun, options);
    assert(contract.hasResolvedGlyphIds && !contract.requiresPlatformTextFallback());
    auto unmarked = missing.shaping.shapedRun;
    unmarked.glyphs.front().notdefFallback = false;
    assert(!GlyphRunPaintContract::build(unmarked, options).hasResolvedGlyphIds);
    InlineItem missingItem;
    missingItem.type = InlineItemType::TextRun;
    missingItem.text = missing.shaping.shapedRun.text;
    missingItem.sourceRange = missing.sourceRange;
    const auto split = missing.shaping.shapedRun.splitInlineItem(missingItem);
    assert(split.size() == 1 && split.front().shapedText);
    assert(split.front().shapedText->glyphs.front().notdefFallback);

    item.text = "\xff";
    assert(provider.build(item, query, options).failureKind == AndroidFontRunFailureKind::InvalidUtf8);

    auto mismatched = std::make_shared<std::unordered_map<std::string, AndroidOwnedFontBlob>>(*fonts);
    (*mismatched)[font.stableFontId].stableFontId = "wrong-identity";
    AndroidFontFallbackResolver mismatch(catalog, mismatched, runtime);
    const auto mismatchResult = mismatch.resolve(query, missingScalar);
    assert(!mismatchResult.ready() && !mismatchResult.usedNotdefFallback);
    assert(mismatchResult.failureKind == AndroidFontFallbackFailureKind::StableIdentityMismatch);

    auto missingCatalog = std::make_shared<AndroidFontFamilyCatalog>();
    auto missingFace = makeAndroidFontCatalogFace(font, {"Latn"}, {"en"}, true);
    missingFace.assetPath = "unavailable.ttf";
    assert(missingCatalog->registerFace(missingFace));
    AndroidFontFallbackResolver unreadable(missingCatalog, {}, runtime);
    const auto unreadableResult = unreadable.resolve(query, missingScalar);
    assert(!unreadableResult.ready() && !unreadableResult.usedNotdefFallback);
    assert(unreadableResult.failureKind == AndroidFontFallbackFailureKind::AssetLoadFailed);
    assert(rejectDamagedFonts(bytes));
    if (const char* directory = std::getenv("MARKLINE_SYSTEM_FONT_DIR")) assert(checkSystemFontFamilies(directory));
    if (const char* extras = std::getenv("MARKLINE_COVERAGE_EXTRA_FONTS")) {
        std::istringstream paths(extras);
        std::string path;
        while (std::getline(paths, path, ':')) {
            std::ifstream extra(path, std::ios::binary);
            const std::vector<uint8_t> data((std::istreambuf_iterator<char>(extra)), {});
            assert(!data.empty());
            AndroidAssetFontProviderRuntime checked([&data](const std::string&) { return data; });
            const auto valid = checked.load(request);
            assert(valid.ready());
            std::cout << "additional valid font accepted: " << path << '\n';
        }
    }
    std::cout << "Android missing-glyph policy: real HarfBuzz .notdef, source mapping, paint contract, UTF-8 and provider failures passed\n";
}
