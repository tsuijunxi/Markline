//
//  android_retained_font_test.cpp
//  Markline
//
//  Created by tsuijunxi on 12/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidFontRunProvider.h"
#include "AndroidFontCatalogRegistry.h"
#include "HarfBuzzTextShaper.h"
#include "Font.h"
#include "AndroidOwnedFontShaper.h"

#include <cassert>
#include <thread>
#include <atomic>
#include <sys/mman.h>
#include <unistd.h>
#include <cstring>

void testAndroidRetainedFont(const std::vector<uint8_t>& bytes) {
    using namespace md;
    AndroidAssetFontProviderRuntime runtime([&](const std::string&) { return bytes; });
    AndroidTypefaceBlobRequest descriptor;
    descriptor.assetPath = "fixture.ttf";
    descriptor.familyName = "Fixture";
    const auto font = runtime.load(descriptor);
    assert(font.ready() && runtime.covers(font, 'A'));
    assert(font.shapingFont && font.shapingFont->blob.face);
    const auto blobA = font.harfBuzzBlob();
    const auto blobB = font.harfBuzzBlob();
    assert(blobA.data.empty() && blobA.backing == font.storage);
    assert(blobA.face == blobB.face && blobA.face == font.shapingFont->blob.face);
    // The catalog can be replaced before an old snapshot first uses its fallback.
    {
        std::atomic<int> mapped{0};
        std::string version = "v1";
        const auto data = FontData::fromVector(std::make_shared<const std::vector<uint8_t>>(bytes));
        AndroidAssetFontProviderRuntime provider({}, [&](const AndroidTypefaceBlobRequest&) {
            ++mapped;
            return AndroidFontMapping{data, version};
        }, [&](const AndroidTypefaceBlobRequest&) { return version; });
        AndroidFontCatalogRegistry registry(provider);
        AndroidFontCatalogManifest manifest;
        manifest.generation = 1;
        AndroidFontManifestFace face;
        face.logicalFamily = "Fixture";
        face.assetPath = "system-font/test.ttf";
        manifest.faces.push_back(face);
        assert(registry.replace(manifest).published && mapped == 0);
        auto snapshot = registry.snapshot();
        AndroidFontCatalogRequest request;
        request.preferredFamilies = {"Fixture"};
        AndroidFontFallbackResolver resolver(snapshot.catalog, snapshot.ownedFonts, provider);
        auto candidates = resolver.retainedCandidates(request);
        assert(candidates.size() == 1 && mapped == 0);
        manifest.generation++;
        assert(registry.replace(manifest).published && mapped == 0);
        std::vector<std::thread> readers;
        for (int i = 0; i < 8; ++i) readers.emplace_back([&] {
            const auto* hit = resolver.resolveRetained(candidates, 'A');
            assert(hit && hit->ready() && hit->shapingFont->blob.face);
            assert(hit == &candidates.front()->materialized());
            assert(resolver.resolve(request, 'A').selectedFont().storage == hit->storage);
        });
        for (auto& worker : readers) worker.join();
        assert(mapped == 1);
        version = "v2";
        const auto stale = registry.snapshot();
        const auto& pending = stale.ownedFonts->begin()->second;
        assert(!pending.materialized().ready() && !pending.materialized().ready() && mapped == 2);
        manifest.faces.front().expectedStableFontId = pending.stableFontId;
        manifest.generation++;
        assert(!registry.replace(manifest).published && mapped == 3);
        manifest.faces.front().expectedStableFontId.clear();
        manifest.faces.front().defaultSans = true;
        assert(registry.replace(manifest).published && mapped == 4);
    }
    // Cache entries do not own bytes after the last font/face has gone away.
    AndroidAssetFontProviderRuntime retired([&](const std::string&) { return bytes; });
    std::weak_ptr<const FontData> retiredStorage;
    {
        auto active = retired.load(descriptor);
        retiredStorage = active.storage;
        auto hit = retired.load(descriptor);
        assert(hit.cacheHit && hit.storage == active.storage && retired.cachedFontCount() == 1);
    }
    assert(retiredStorage.expired() && retired.cachedFontCount() == 0);
    {
        auto active = retired.load(descriptor);
        const auto retainedFace = active.shapingFont->blob.face;
        retiredStorage = active.storage;
        active = {};
        assert(!retiredStorage.expired()); // A HarfBuzz face is an active owner too.
    }
    assert(retiredStorage.expired());

    const auto compare = [](const ShapedTextRun& a, const ShapedTextRun& b) {
        assert(a.text == b.text && a.direction == b.direction && a.advanceX == b.advanceX && a.advanceY == b.advanceY);
        assert(a.glyphs.size() == b.glyphs.size() && a.clusters.size() == b.clusters.size());
        for (size_t i = 0; i < a.glyphs.size(); ++i) {
            const auto& x = a.glyphs[i]; const auto& y = b.glyphs[i];
            assert(x.glyphId == y.glyphId && x.xAdvance == y.xAdvance && x.yAdvance == y.yAdvance);
            assert(x.xOffset == y.xOffset && x.yOffset == y.yOffset);
            assert(x.sourceRange.start == y.sourceRange.start && x.sourceRange.end == y.sourceRange.end);
        }
        for (size_t i = 0; i < a.clusters.size(); ++i) {
            const auto& x = a.clusters[i]; const auto& y = b.clusters[i];
            assert(x.textStart == y.textStart && x.textEnd == y.textEnd && x.glyphStart == y.glyphStart && x.glyphEnd == y.glyphEnd);
        }
    };
    // Only a successful trusted mapping can bypass byte hashing. Identity must
    // separate face styles and file versions, but survive a point-size change.
    std::string version = "1";
    bool available = true;
    AndroidAssetFontProviderRuntime system([&](const std::string&) { return bytes; },
        [&](const AndroidTypefaceBlobRequest&) -> AndroidFontMapping {
            return {available ? font.storage : nullptr, version};
        });
    auto face = descriptor;
    face.assetPath = "system-font/fixture.ttf";
    const auto regular = system.load(face);
    const auto content = runtime.load(face).stableFontId;
    assert(regular.ready() && regular.stableFontId != content);
    assert(system.load(face, true).stableFontId == content);
    face.fontSize++;
    assert(system.load(face).cacheHit);
    face.weight = 700;
    assert(system.load(face).stableFontId != regular.stableFontId);
    face.weight = 400;
    face.variations.push_back({"wght", 401.0});
    assert(system.load(face).stableFontId != regular.stableFontId);
    face.variations.clear();
    version = "2";
    assert(system.load(face).stableFontId != regular.stableFontId);
    available = false;
    assert(system.load(face).stableFontId == content);

    // A mapped backing has the same font identity and glyphs as a vector. Cache
    // clear/replacement must not unmap bytes still used by a font or a shaped run.
    std::atomic<int> unmapped{0};
    int fallbackReads = 0;
    AndroidAssetFontProviderRuntime mapped([&](const std::string&) { ++fallbackReads; return bytes; },
        [&](const AndroidTypefaceBlobRequest& request) -> AndroidFontMapping {
            if (request.assetPath != "mapped.ttf") return {};
            void* data = mmap(nullptr, bytes.size(), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
            assert(data != MAP_FAILED);
            std::memcpy(data, bytes.data(), bytes.size());
            assert(mprotect(data, bytes.size(), PROT_READ) == 0);
            std::shared_ptr<const void> owner(data, [&](const void* memory) {
                assert(munmap(const_cast<void*>(memory), bytes.size()) == 0); ++unmapped;
            });
            return {std::make_shared<const FontData>(std::move(owner), static_cast<const uint8_t*>(data), bytes.size()), {}};
        });
    auto mappedRequest = descriptor;
    mappedRequest.assetPath = "mapped.ttf";
    {
        auto mappedFont = mapped.load(mappedRequest);
        auto vectorFont = runtime.load(mappedRequest);
        assert(mappedFont.ready() && mappedFont.stableFontId == vectorFont.stableFontId && fallbackReads == 0);
        auto reused = mapped.load(mappedRequest);
        assert(reused.cacheHit && reused.storage == mappedFont.storage && unmapped == 1);
        TextShaperOptions mappedOptions;
        mappedOptions.fontSize = 21;
        const auto expected = AndroidOwnedFontShaper::shape(vectorFont, "office AV", mappedOptions, "Latn", {7, 16});
        auto actual = AndroidOwnedFontShaper::shape(mappedFont, "office AV", mappedOptions, "Latn", {7, 16});
        compare(expected.shapedRun, actual.shapedRun);
        auto retainedBlob = mappedFont.harfBuzzBlob();
        auto heldFace = retainedBlob.face;
        mapped.clear(); mappedFont = {}; reused = {};
        assert(unmapped == 1 && actual.storage && retainedBlob.backing);
        HarfBuzzFontRequest retainedRequest;
        retainedRequest.familyName = "Fixture";
        const auto handle = HarfBuzzFontHandle::prepare(retainedRequest, retainedBlob);
        const auto afterClear = HarfBuzzTextShaper::shapeFontFace("office AV", handle, mappedOptions, "Latn", {7, 16});
        compare(expected.shapedRun, afterClear);
    }
    assert(unmapped == 2 && mapped.cachedFontCount() == 0);
    assert(mapped.load(descriptor).ready() && fallbackReads == 1);

    // Share only the immutable face: concurrent sizes/directions/features must
    // exactly match independently prepared fonts, including clusters/source maps.
    std::vector<std::thread> shapers;
    for (int worker = 0; worker < 4; ++worker) shapers.emplace_back([&, worker] {
        TextShaperOptions shapeOptions;
        shapeOptions.fontSize = 11 + worker * 7;
        shapeOptions.direction = worker % 2 ? TextDirection::RightToLeft : TextDirection::LeftToRight;
        shapeOptions.features.push_back({"liga", worker % 2 == 0});
        for (const std::string text : {std::string(u8"office ffi AV café café"), std::string(u8"العربية नमस्ते 中文 😀")}) {
            const SourceRange range{31, 31 + static_cast<int>(text.size())};
            const auto original = HarfBuzzTextShaper::shapeFontFace(text, font.storage->data(), font.storage->size(), font.faceIndex, shapeOptions, "Latn", range);
            for (int repeat = 0; repeat < 8; ++repeat) {
                const auto retained = AndroidOwnedFontShaper::shape(font, text, shapeOptions, "Latn", range);
                assert(retained.ready());
                compare(original, retained.shapedRun);
            }
        }
    });
    for (auto& thread : shapers) thread.join();
    std::vector<uint8_t> expected(1024);
    for (int scalar = 0; scalar < 1024; ++scalar) {
        expected[scalar] = HarfBuzzTextShaper::fontCoversCodePoint(bytes.data(), bytes.size(), scalar, 0);
    }
    std::vector<std::thread> readers;
    for (int worker = 0; worker < 4; ++worker) readers.emplace_back([&] {
        for (int scalar = 0; scalar < 1024; ++scalar) assert(runtime.covers(font, scalar) == (expected[scalar] != 0));
    });
    for (auto& reader : readers) reader.join();
    assert(!runtime.covers(font, -1) && !runtime.covers(font, 0x110000));

    auto replaced = font;
    replaced.storage = FontData::fromVector(std::make_shared<const std::vector<uint8_t>>(bytes));
    assert(runtime.covers(replaced, 'A') == runtime.covers(font, 'A'));
    replaced.faceIndex = 1;
    assert(runtime.covers(replaced, 'A') == HarfBuzzTextShaper::fontCoversCodePoint(
        bytes.data(), bytes.size(), 'A', 1)); // changed descriptors use the original path

    auto catalog = std::make_shared<AndroidFontFamilyCatalog>();
    assert(catalog->registerFace(makeAndroidFontCatalogFace(font, {"Latn"}, {"en"}, true)));
    auto fonts = std::make_shared<std::unordered_map<std::string, AndroidOwnedFontBlob>>();
    (*fonts)[font.stableFontId] = font;
    auto fast = std::make_shared<AndroidFontFallbackResolver>(catalog, fonts, runtime);
    auto diagnostic = std::make_shared<AndroidFontFallbackResolver>(catalog, fonts, runtime,
        [&](const AndroidOwnedFontBlob& f, int32_t scalar) { return runtime.covers(f, scalar); });
    AndroidFontCatalogRequest request;
    request.preferredFamilies = {"Fixture"}; request.weight = 700;
    assert(fast->resolveRetained(request, 'A') == &fonts->at(font.stableFontId));
    assert(!fast->resolveRetained(request, 0x10fffd));
    assert(!diagnostic->resolveRetained(request, 'A'));
    const auto bound = fast->retainedCandidates(request);
    assert(!bound.empty() && diagnostic->retainedCandidates(request).empty());
    for (int32_t scalar = -1; scalar <= 1024; ++scalar) {
        const auto* selected = fast->resolveRetained(bound, scalar);
        const auto reference = diagnostic->resolve(request, scalar);
        if (selected) {
            assert(reference.ready() && !reference.usedNotdefFallback);
            assert(selected->stableFontId == reference.selectedFont().stableFontId);
        } else {
            assert(!reference.ready() || reference.usedNotdefFallback);
        }
    }
    assert(!fast->resolveRetained(bound, 0xd800));
    assert(!fast->resolveRetained(bound, 0x110000));
    assert(!fast->resolveRetained(AndroidFontFallbackResolver::RetainedCandidates{nullptr, &font}, 'A'));
    assert(fast->resolveRetained(AndroidFontFallbackResolver::RetainedCandidates{&font, nullptr}, 'A') == &font);

    // Two usable fonts must keep catalog priority; a previous font that covers
    // the next scalar must never replace the first covering candidate.
    auto secondDescriptor = descriptor;
    secondDescriptor.assetPath = "second.ttf";
    secondDescriptor.familyName = "Preferred";
    const auto secondFont = runtime.load(secondDescriptor);
    assert(catalog->registerFace(makeAndroidFontCatalogFace(secondFont, {"Latn"}, {"en"})));
    (*fonts)[secondFont.stableFontId] = secondFont;
    auto orderedRequest = request;
    orderedRequest.preferredFamilies = {"Preferred", "Fixture"};
    const auto ordered = fast->retainedCandidates(orderedRequest);
    assert(fast->resolveRetained(ordered, 'A')->stableFontId == secondFont.stableFontId);
    // The already-bound order remains usable; each binding retains its own order.
    assert(fast->resolveRetained(bound, 'A')->stableFontId == font.stableFontId);
    std::vector<std::thread> candidateReaders;
    for (int worker = 0; worker < 4; ++worker) candidateReaders.emplace_back([&] {
        const auto local = fast->retainedCandidates(orderedRequest);
        for (int repeat = 0; repeat < 128; ++repeat) {
            assert(fast->resolveRetained(local, 'A')->stableFontId == secondFont.stableFontId);
        }
    });
    for (auto& reader : candidateReaders) reader.join();

    InlineItem item;
    item.type = InlineItemType::TextRun;
    item.text = "A\xf4\x8f\xbf\xbd" "BAB";
    item.sourceRange = {20, 28};
    TextShaperOptions options;
    options.fontSize = 23; options.fontStyle = Font::BOLD;
    const auto a = AndroidFontRunProvider(fast).build(item, request, options);
    const auto b = AndroidFontRunProvider(diagnostic).build(item, request, options);
    assert(a.ready && b.ready && a.runs.size() == b.runs.size());
    for (size_t i = 0; i < a.runs.size(); ++i) {
        const auto& x = a.runs[i]; const auto& y = b.runs[i];
        assert(x.font.stableFontId == y.font.stableFontId && x.font.request.fontSize == y.font.request.fontSize);
        assert(x.font.request.fontStyle == y.font.request.fontStyle && x.usedNotdefFallback == y.usedNotdefFallback);
        assert(x.textStart == y.textStart && x.textEnd == y.textEnd && x.script == y.script && x.language == y.language);
        assert(x.sourceRange.start == y.sourceRange.start && x.sourceRange.end == y.sourceRange.end);
        const auto& gx = x.shaping.shapedRun.glyphs; const auto& gy = y.shaping.shapedRun.glyphs;
        assert(gx.size() == gy.size());
        for (size_t j = 0; j < gx.size(); ++j) {
            assert(gx[j].glyphId == gy[j].glyphId && gx[j].xAdvance == gy[j].xAdvance && gx[j].xOffset == gy[j].xOffset);
            assert(gx[j].yAdvance == gy[j].yAdvance && gx[j].yOffset == gy[j].yOffset);
            assert(gx[j].sourceRange.start == gy[j].sourceRange.start && gx[j].sourceRange.end == gy[j].sourceRange.end);
        }
    }
    assert(fonts->at(font.stableFontId).request.fontSize == font.request.fontSize);
    auto changed = font;
    changed.request.fontStyle = Font::BOLD;
    changed.faceIndex = 1;
    changed.storage = FontData::fromVector(std::make_shared<const std::vector<uint8_t>>(bytes));
    assert(!changed.harfBuzzBlob().face && changed.harfBuzzBlob().fontStyle == Font::BOLD);
    TextShaperOptions changedOptions;
    const auto rawChanged = HarfBuzzTextShaper::shapeFontFace("AB", bytes.data(), bytes.size(), 1, changedOptions, "Latn", {0, 2});
    compare(rawChanged, AndroidOwnedFontShaper::shape(changed, "AB", changedOptions, "Latn", {0, 2}).shapedRun);
    runtime.clear();
    assert(runtime.covers(font, 'A')); // retained bytes/font survive cache clear
}
