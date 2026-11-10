//
//  PlatformFontProvider_iOS.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "CoreTextFontBlobBridge.h"
#include "PlatformFontBridge.h"
#include "FontFallbackRuntime.h"
#include "GenerationObserverRegistry.h"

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

struct CoreTextFontDataCacheStats {
    size_t hits = 0;
    size_t misses = 0;
    size_t loads = 0;
    size_t loadedBytes = 0;
    size_t maxEntries = 0;
    size_t maxBytes = 0;
    size_t coverageHits = 0;
    size_t coverageMisses = 0;
    size_t coverageEvaluations = 0;
    size_t maxCoverageEntries = 0;
    size_t memoryPressurePurges = 0;
    uint64_t lastRolloverGeneration = 0;
    uint64_t rolloverNotificationSequence = 0;
    size_t rolloverObserverCount = 0;
};

class PlatformFontProvider final {
public:
    static PlatformFontBlobProvider blobProvider();
    static PlatformFontCoverageProvider coverageProvider();
    static void registerFamily(const std::string& familyName, const std::string& regularName, const std::string& semiBoldName, const std::string& boldName);
    // Returns an owned CoreText font. The caller must release it.
    static CTFontRef createFont(const std::string& familyName, int fontStyle, int fontSize);
    static PlatformProviderMetadata metadata(const CoreTextFontBlobRequest& request);
    static GlyphFontCreateResolver glyphFontResolver();
    static CoreTextFontDataCacheStats cacheStats();
    static uint64_t currentGeneration();
    static GenerationObserverNotification lastGenerationNotification();
    static FontGenerationObserverToken observeGeneration(FontGenerationObserver observer);
    static void removeGenerationObserver(uint64_t observerId);
    static std::shared_ptr<FontFallbackRuntime> sharedFallbackRuntime();
    static void clearCache();
    static void purgeCachesForMemoryPressure();
};

}
