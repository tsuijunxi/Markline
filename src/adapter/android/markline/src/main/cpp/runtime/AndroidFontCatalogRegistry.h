//
//  AndroidFontCatalogRegistry.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "AndroidAssetFontProviderRuntime.h"
#include "AndroidFontFamilyCatalog.h"
#include "GenerationObserverRegistry.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace md {

struct AndroidFontManifestFace {
    std::string logicalFamily;
    std::string assetPath;
    std::string expectedStableFontId;
    unsigned int faceIndex = 0;
    int weight = 400;
    bool italic = false;
    bool defaultSans = false;
    bool emoji = false;
    std::vector<std::string> scripts;
    std::vector<std::string> locales;
};

struct AndroidFontCatalogManifest {
    uint64_t generation = 0;
    std::vector<AndroidFontManifestFace> faces;
};

struct AndroidFontCatalogSnapshot {
    uint64_t generation = 0;
    std::shared_ptr<const AndroidFontFamilyCatalog> catalog;
    std::shared_ptr<const std::unordered_map<std::string, AndroidOwnedFontBlob>> ownedFonts;

    bool ready() const;
};

struct AndroidFontCatalogInstallResult {
    uint64_t requestedGeneration = 0;
    uint64_t publishedGeneration = 0;
    size_t loadedFaceCount = 0;
    uint64_t observerNotificationSequence = 0;
    size_t observerCount = 0;
    bool published = false;
    std::string diagnostic;
};

class AndroidFontCatalogRegistry {
public:
    using GenerationObserver = GenerationObserverRegistry::Observer;

    explicit AndroidFontCatalogRegistry(AndroidAssetFontProviderRuntime& runtime);

    AndroidFontCatalogInstallResult replace(const AndroidFontCatalogManifest& manifest);
    AndroidFontCatalogSnapshot snapshot() const;
    void clear();
    uint64_t addGenerationObserver(GenerationObserver observer);
    GenerationObserverRegistry::Subscription subscribeGenerationObserver(GenerationObserver observer);
    void removeGenerationObserver(uint64_t observerId);
    GenerationObserverNotification lastGenerationNotification() const;

private:
    AndroidAssetFontProviderRuntime& runtime_;
    mutable std::mutex mutex_;
    uint64_t generation_ = 0;
    std::shared_ptr<const AndroidFontFamilyCatalog> catalog_;
    std::shared_ptr<const std::unordered_map<std::string, AndroidOwnedFontBlob>> ownedFonts_;
    GenerationObserverRegistry generationObservers_;
};


}
