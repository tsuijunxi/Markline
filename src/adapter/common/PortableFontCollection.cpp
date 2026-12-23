//
//  PortableFontCollection.cpp
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "PortableFontCollection.h"
#include "HarfBuzz.h"
#include "Font.h"

#include <algorithm>
#include <atomic>
#include <set>
#include <utility>
#include <hb.h>

namespace md {
namespace {
std::atomic<uint64_t> nextCollection{1};
int styleBits(int style) { return style & (Font::BOLD | Font::ITALIC); }
}

std::shared_ptr<const PortableFontCollection> PortableFontCollection::create(std::vector<HarfBuzzFontBlob> fonts) {
    if (fonts.empty()) return {};
    auto result = std::shared_ptr<PortableFontCollection>(new PortableFontCollection());
    result->generation_ = nextCollection.fetch_add(1, std::memory_order_relaxed);
    std::set<std::pair<std::string, int>> identities;
    for (auto& font : fonts) {
        if (font.familyName.empty() || !identities.emplace(font.familyName, styleBits(font.fontStyle)).second) return {};
        if (!font.data.empty()) {
            font.sharedData = std::make_shared<const std::vector<uint8_t>>(std::move(font.data));
        }
        // Table-backed native fonts already own their face/tables. Byte-backed
        // assets are validated once, before any background shaping can use them.
        if (!font.face) {
            if (!font.byteSize() || font.byteSize() > UINT32_MAX) return {};
            hb_blob_t* bytes = hb_blob_create(reinterpret_cast<const char*>(font.bytes()),
                static_cast<unsigned int>(font.byteSize()), HB_MEMORY_MODE_READONLY, nullptr, nullptr);
            hb_face_t* face = hb_face_create(bytes, font.faceIndex);
            font.unitsPerEm = static_cast<int>(hb_face_get_upem(face));
            const bool valid = hb_face_get_glyph_count(face) > 0 && font.unitsPerEm > 0;
            hb_face_destroy(face);
            hb_blob_destroy(bytes);
            if (!valid) return {};
            if (!font.backing) font.backing = FontData::fromVector(font.sharedData);
            font.face = adapters::makeHarfBuzzFaceFromData(font.backing, font.faceIndex, false);
        }
        if (!font.face || font.unitsPerEm <= 0) return {};
        // Identity includes the immutable collection and entry, never just a name.
        font.fingerprint = "portable:" + std::to_string(result->generation_) + ":" + std::to_string(result->fonts_.size());
        font.applyFontTracking = false;
        if (result->emojiFamily_.empty() && adapters::harfBuzzFaceHasColorGlyphs(font.face))
            result->emojiFamily_ = font.familyName;
        result->fonts_.push_back(std::move(font));
    }
    result->primaryFamily_ = result->fonts_.front().familyName;
    return result;
}

std::shared_ptr<const PortableFontCollection> PortableFontCollection::fromProviders(
    PlatformFontBlobProvider blobs, PlatformFontCoverageProvider coverage, GlyphDrawingProvider drawing) {
    if (!blobs || !coverage) return {};
    auto result = std::shared_ptr<PortableFontCollection>(new PortableFontCollection());
    result->generation_ = nextCollection.fetch_add(1, std::memory_order_relaxed);
    result->primaryFamily_ = "System";
    result->emojiFamily_ = "SystemEmoji";
    result->systemBlobs_ = std::move(blobs);
    result->systemCoverage_ = std::move(coverage);
    result->systemDrawing_ = std::move(drawing);
    PlatformFontBridgeRequest request;
    request.familyName = "System";
    if (!result->systemBlobs_(request).isValid()) return {};
    return result;
}

adapters::HarfBuzzGlyphDrawing PortableFontCollection::glyphDrawing(const PlatformFontBridgeRequest& request,
    const HarfBuzzFontBlob& font, uint32_t glyph) const {
    if (systemDrawing_) return systemDrawing_(request, glyph);
    return adapters::extractHarfBuzzGlyphDrawing(font.face, glyph, font.variations.get());
}

const HarfBuzzFontBlob* PortableFontCollection::find(const std::string& family, int style) const {
    const HarfBuzzFontBlob* best = nullptr;
    int score = 3;
    for (const auto& font : fonts_) {
        if (font.familyName != family) continue;
        const int difference = styleBits(font.fontStyle) ^ styleBits(style);
        const int nextScore = ((difference & Font::BOLD) != 0) + ((difference & Font::ITALIC) != 0);
        if (nextScore < score) { best = &font; score = nextScore; }
    }
    return best;
}

HarfBuzzFontBlob PortableFontCollection::resolveFont(const PlatformFontBridgeRequest& request) const {
    if (systemBlobs_) return systemBlobs_(request);
    const auto* font = find(request.familyName, request.fontStyle);
    return font ? *font : HarfBuzzFontBlob{};
}

PlatformFontCoverageResult PortableFontCollection::resolveCoverage(const PlatformFontCoverageRequest& request) const {
    if (systemCoverage_) return systemCoverage_(request);
    PlatformFontCoverageResult result;
    result.request = request;
    auto accept = [&](const HarfBuzzFontBlob* font) {
        if (!font || !adapters::harfBuzzFaceCoversCodePoint(font->face, request.codePoint)) return false;
        result.covered = true;
        result.resolvedFamilyName = font->familyName;
        return true;
    };
    if (accept(find(request.font.familyName, request.font.fontStyle))) return result;
    // Test the best style of each family once; do not accidentally pick a
    // different regular face before a family's registered bold face.
    for (size_t index = 0; index < fonts_.size(); ++index) {
        const auto& family = fonts_[index].familyName;
        bool seen = false;
        for (size_t previous = 0; previous < index; ++previous) if (fonts_[previous].familyName == family) { seen = true; break; }
        if (!seen && family != request.font.familyName && accept(find(family, request.font.fontStyle))) return result;
    }
    return result;
}

FontFallbackOptions PortableFontCollection::fallbackOptions(const TextShaperOptions& shaping) const {
    auto options = FontFallbackOptions::fromShapingOptions(shaping);
    options.fallbackFont.familyName = systemBlobs_ ? "SystemFallback" : primaryFamily();
    options.emojiFont.familyName = emojiFamily_.empty() ? primaryFamily() : emojiFamily_;
    return options;
}

std::shared_ptr<FontFallbackRuntime> PortableFontCollection::createTextRuntime() const {
    auto owner = shared_from_this();
    return std::make_shared<FontFallbackRuntime>(
        [owner](const PlatformFontBridgeRequest& request) { return owner->resolveFont(request); },
        [owner](const PlatformFontCoverageRequest& request) { return owner->resolveCoverage(request); });
}

std::shared_ptr<ParagraphLayoutRuntime> PortableFontCollection::createLayoutRuntime(int fontSize) const {
    if (fontSize <= 0) return {};
    auto executor = std::make_shared<ParagraphLayoutTransactionExecutor>(createTextRuntime());
    ParagraphLayoutTransactionExecutionOptions options;
    auto& runtime = options.textRuntimeOptions;
    runtime.platform = PlatformFontBridgeKind::PortableFontData;
    runtime.shaperOptions.fontName = primaryFamily();
    runtime.shaperOptions.fontSize = fontSize;
    runtime.fallbackOptions = fallbackOptions(runtime.shaperOptions);
    runtime.fontGeneration = generation_;
    runtime.allowFallbackShaper = false;
    runtime.requireRealShaping = true;
    options.requireCommittedShaping = true;
    return std::make_shared<ParagraphLayoutRuntime>(std::move(executor), std::move(options),
        ParagraphLayoutRuntime::nextDocumentGeneration(), generation_);
}

} // namespace md
