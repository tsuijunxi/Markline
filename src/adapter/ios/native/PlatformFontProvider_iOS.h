//
//  PlatformFontProvider_iOS.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "PlatformFontBridge.h"
#include "FontFallbackRuntime.h"
#include "GenerationObserverRegistry.h"
#include "FontCacheDiagnostics.h"

#include <CoreText/CoreText.h>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace md {

using FontGenerationObserverToken = GenerationObserverRegistry::Subscription;
using FontGenerationObserver = GenerationObserverRegistry::Observer;

struct ResolvedGlyphFont {
    CTFontRef font = nullptr;
    std::string stableFontId;
    uint64_t fontGeneration = 0;
};

using GlyphFontCreateResolver = std::function<ResolvedGlyphFont(const std::string& stableFontId, int fontSize, uint64_t fontGeneration)>;


class PlatformFontProvider final {
public:
    static PlatformFontBlobProvider blobProvider();
    static PlatformFontCoverageProvider coverageProvider();
    static void registerFamily(const std::string& familyName, const std::string& regularName, const std::string& semiBoldName, const std::string& boldName);
    // Returns an owned CoreText font. The caller must release it.
    static CTFontRef createFont(const std::string& familyName, int fontStyle, int fontSize);
    static GlyphFontCreateResolver glyphFontResolver();
    // Resolve representative characters and retain font data/fingerprints only.
    // No Markdown parsing, shaping result or paragraph layout is produced.
    static bool prewarmFonts(const std::string& characters, const FontFallbackOptions& options);
    static CoreTextFontDataCacheStats cacheStats();
    static uint64_t currentGeneration();
    static GenerationObserverNotification lastGenerationNotification();
    static FontGenerationObserverToken observeGeneration(FontGenerationObserver observer);
    static void removeGenerationObserver(uint64_t observerId);
    static std::shared_ptr<FontFallbackRuntime> sharedFallbackRuntime();
    // Clearing font bindings invalidates published font identities and shared shaping caches.
    static void clearCache();
    static void purgeCachesForMemoryPressure();
};

}
