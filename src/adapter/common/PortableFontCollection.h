//
//  PortableFontCollection.h
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "FontFallbackRuntime.h"
#include "ParagraphLayoutRuntime.h"
#include "HarfBuzz.h"

#include <memory>
#include <vector>

namespace md {

// Immutable font assets/native table faces supplied by Flutter or HarmonyOS.
// A new collection gets a new identity; existing documents retain their old fonts.
class PortableFontCollection final : public std::enable_shared_from_this<PortableFontCollection> {
public:
    using GlyphDrawingProvider = std::function<adapters::HarfBuzzGlyphDrawing(const PlatformFontBridgeRequest&, uint32_t)>;
    // Registration order is fallback priority. Duplicate family/style pairs are rejected.
    // Byte vectors are transferred to shared backing rather than copied per shape.
    static std::shared_ptr<const PortableFontCollection> create(std::vector<HarfBuzzFontBlob> fonts);

    // Device fonts without platform views or Dart callbacks.
    static std::shared_ptr<const PortableFontCollection> createSystem();
    static std::shared_ptr<const PortableFontCollection> fromProviders(
        PlatformFontBlobProvider blobs, PlatformFontCoverageProvider coverage,
        GlyphDrawingProvider drawing = {});
    adapters::HarfBuzzGlyphDrawing glyphDrawing(const PlatformFontBridgeRequest& request,
        const HarfBuzzFontBlob& font, uint32_t glyph) const;

    // Only immutable entries have collection-scoped, variation-stable fingerprints.
    bool hasFixedCatalog() const { return !fonts_.empty(); }
    uint64_t generation() const { return generation_; }
    const std::string& primaryFamily() const { return primaryFamily_; }
    HarfBuzzFontBlob resolveFont(const PlatformFontBridgeRequest& request) const;
    PlatformFontCoverageResult resolveCoverage(const PlatformFontCoverageRequest& request) const;
    // Resolve generic runtime candidates to this immutable asset catalog. In
    // particular, default-ignorable emoji joiners must not retain a fake alias.
    FontFallbackOptions fallbackOptions(const TextShaperOptions& shaping) const;
    std::shared_ptr<FontFallbackRuntime> createTextRuntime() const;
    std::shared_ptr<ParagraphLayoutRuntime> createLayoutRuntime(int fontSize) const;

private:
    PortableFontCollection() = default;
    const HarfBuzzFontBlob* find(const std::string& family, int style) const;
    std::vector<HarfBuzzFontBlob> fonts_;
    uint64_t generation_ = 0;
    std::string emojiFamily_;
    std::string primaryFamily_;
    PlatformFontBlobProvider systemBlobs_;
    PlatformFontCoverageProvider systemCoverage_;
    GlyphDrawingProvider systemDrawing_;
};

} // namespace md
