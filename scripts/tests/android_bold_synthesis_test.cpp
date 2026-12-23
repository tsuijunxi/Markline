//
//  android_bold_synthesis_test.cpp
//  Markline
//
//  Created by tsuijunxi on 11/13/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidFontStyleSynthesis.h"
#include "AndroidOwnedFontShaper.h"
#include "AndroidHarfBuzzGlyphOutlineExtractor.h"
#include "AndroidGlyphOutlinePathBackend.h"
#include "AndroidRetainedGlyphBackend.h"
#include "AndroidFontFamilyCatalog.h"
#include "AndroidFontFallbackResolver.h"

#include <cassert>
#include <cmath>
#include <iostream>

void testAndroidBoldSynthesis(const std::vector<uint8_t>& bytes) {
    using namespace md;
    assert(androidSyntheticBoldStrokeWidth(48, Font::BOLD, 400, false) == 2);
    assert(androidSyntheticBoldStrokeWidth(48, Font::BOLD | Font::ITALIC, 400, false) == 2);
    assert(androidSyntheticBoldStrokeWidth(48, Font::PLAIN, 400, false) == 0);
    assert(androidSyntheticBoldStrokeWidth(48, Font::BOLD, 700, false) == 0);
    assert(androidSyntheticBoldStrokeWidth(48, Font::BOLD, 600, false) == 0);
    assert(androidSyntheticBoldStrokeWidth(48, Font::BOLD, 400, true) == 0);
    assert(androidSyntheticBoldStrokeWidth(0, Font::BOLD, 400, false) == 0);
    assert(androidSyntheticBoldStrokeWidth(48, Font::BOLD, 0, false) == 0);

    AndroidAssetFontProviderRuntime runtime([&bytes](const std::string&) { return bytes; });
    AndroidTypefaceBlobRequest descriptor;
    descriptor.familyName = "Fixture";
    descriptor.assetPath = "regular.ttf";
    auto regular = runtime.load(descriptor);
    assert(regular.ready());
    TextShaperOptions options;
    options.fontName = descriptor.familyName;
    options.fontSize = 48;
    auto plain = AndroidOwnedFontShaper::shape(regular, "AA", options, "Latn", {0, 2});
    options.fontStyle = Font::BOLD;
    auto bold = AndroidOwnedFontShaper::shape(regular, "AA", options, "Latn", {0, 2});
    assert(plain.ready() && bold.ready());
    assert(plain.stableFontId == bold.stableFontId);
    assert(plain.shapedRun.advanceX == bold.shapedRun.advanceX);
    assert(plain.shapedRun.glyphs.size() == bold.shapedRun.glyphs.size());
    for (size_t i = 0; i < bold.shapedRun.glyphs.size(); ++i) {
        const auto& a = plain.shapedRun.glyphs[i];
        const auto& b = bold.shapedRun.glyphs[i];
        assert(a.glyphId == b.glyphId && a.xAdvance == b.xAdvance && a.xOffset == b.xOffset && a.yOffset == b.yOffset);
        assert(a.sourceRange.start == b.sourceRange.start && a.sourceRange.end == b.sourceRange.end);
    }

    GlyphRunPaintRequest request;
    request.run = std::make_shared<const GlyphRunPaintContract>(GlyphRunPaintContract::build(bold.shapedRun, options));
    request.stableFontId = regular.stableFontId;
    request.fontGeneration = 1;
    request.originX = 5;
    request.originY = 70;
    AndroidRetainedGlyphPaintOptions retainedOptions;
    retainedOptions.apiLevel = 31;
    retainedOptions.currentFontGeneration = 1;
    size_t nativeCalls = 0;
    assert(AndroidRetainedGlyphBackend::paint(request, [&](const AndroidGlyphDrawRequest& draw) {
        ++nativeCalls;
        assert(draw.fontStyle == Font::BOLD && draw.fontSize == 48);
        assert(draw.stableFontId == regular.stableFontId && draw.fontGeneration == 1);
        for (size_t i = 0; i < draw.glyphIds.size(); ++i) {
            assert(draw.glyphIds[i] == request.run->glyphs[i].glyphId);
            assert(std::abs(draw.positions[i * 2] - (request.originX + request.run->glyphs[i].x)) < 0.001);
            assert(std::abs(draw.positions[i * 2 + 1] - (request.originY + request.run->glyphs[i].y)) < 0.001);
        }
        return AndroidGlyphSinkStatus::Drawn;
    }, retainedOptions).drawn());
    assert(nativeCalls == 1);

    AndroidGlyphOutlineCache cache;
    size_t extracts = 0;
    auto provider = [&](const std::string& id, uint64_t generation, uint32_t glyphId) {
        assert(id == regular.stableFontId && generation == 1);
        ++extracts;
        return AndroidHarfBuzzGlyphOutlineExtractor::extract(regular, glyphId);
    };
    size_t pathCalls = 0;
    auto drawPath = [&](const AndroidGlyphPathDrawRequest& draw) {
        ++pathCalls;
        assert(draw.boldStrokeWidth == androidSyntheticBoldStrokeWidth(48, Font::BOLD, 400, false));
        assert(draw.stableFontId == regular.stableFontId && !draw.commands.empty());
        return AndroidGlyphPathSinkStatus::Drawn;
    };
    const auto paintedPath = AndroidGlyphPathBackend::paint(request, cache, provider, drawPath);
    assert(paintedPath.drawn());
#if defined(DEBUG) && DEBUG
    assert(paintedPath.glyphCount == request.run->glyphs.size());
    assert(paintedPath.cacheHits == request.run->glyphs.size() - 1);
#else
    assert(paintedPath.glyphCount == 0 && paintedPath.cacheHits == 0);
#endif
    assert(pathCalls == request.run->glyphs.size() && extracts == 1);
    const size_t entries = cache.size();
    options.fontStyle = Font::PLAIN;
    request.run = std::make_shared<const GlyphRunPaintContract>(GlyphRunPaintContract::build(plain.shapedRun, options));
    assert(AndroidGlyphPathBackend::paint(request, cache, provider, [](const AndroidGlyphPathDrawRequest& draw) {
        assert(draw.boldStrokeWidth == 0);
        return AndroidGlyphPathSinkStatus::Drawn;
    }).drawn());
    assert(cache.size() == entries && extracts == 1);

    descriptor.assetPath = "bold.ttf";
    descriptor.weight = 700;
    const auto physicalBold = runtime.load(descriptor);
    const auto outline = AndroidHarfBuzzGlyphOutlineExtractor::extract(physicalBold, bold.shapedRun.glyphs.front().glyphId);
    assert(outline.ready() && outline.fontWeight == 700);
    request.stableFontId = physicalBold.stableFontId;
    options.fontStyle = Font::BOLD;
    request.run = std::make_shared<const GlyphRunPaintContract>(GlyphRunPaintContract::build(bold.shapedRun, options));
    assert(AndroidGlyphPathBackend::paint(request, cache, [&](const std::string&, uint64_t, uint32_t id) {
        return AndroidHarfBuzzGlyphOutlineExtractor::extract(physicalBold, id);
    }, [](const AndroidGlyphPathDrawRequest& draw) {
        assert(draw.boldStrokeWidth == 0);
        return AndroidGlyphPathSinkStatus::Drawn;
    }).drawn());
    AndroidFontFamilyCatalog catalog;
    assert(catalog.registerFace(makeAndroidFontCatalogFace(regular, {"Hani"}, {"zh"})));
    assert(catalog.registerFace(makeAndroidFontCatalogFace(physicalBold, {"Hani"}, {"zh"})));
    AndroidFontCatalogRequest catalogRequest;
    catalogRequest.preferredFamilies = {"Fixture"};
    catalogRequest.script = "Hani";
    catalogRequest.weight = 700;
    const auto selected = catalog.resolve(catalogRequest);
    assert(selected.ready() && selected.candidates.front().face.weight == 700 && selected.candidates.front().exactStyleMatch);
    std::cout << "Android bold synthesis: physical bold preference, no double/color emboldening, retained positions, path ink policy and shared outline cache passed\n";
}
