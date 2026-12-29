//
//  AndroidFontCatalogRegistry.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidFontCatalogRegistry.h"

#include "AndroidFontFallbackResolver.h"

#include <sstream>

namespace md {

bool AndroidFontCatalogSnapshot::ready() const {
    return generation > 0 && catalog && catalog->faceCount() > 0;
}

AndroidFontCatalogRegistry::AndroidFontCatalogRegistry(AndroidAssetFontProviderRuntime& runtime) : runtime_(runtime) {}

AndroidFontCatalogInstallResult AndroidFontCatalogRegistry::replace(const AndroidFontCatalogManifest& manifest) {
    AndroidFontCatalogInstallResult result;
    result.requestedGeneration = manifest.generation;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        result.publishedGeneration = generation_;
        if (manifest.generation == 0 || manifest.generation <= generation_) {
            result.diagnostic = "font catalog generation must increase";
            return result;
        }
    }
    if (manifest.faces.empty()) {
        result.diagnostic = "font catalog manifest requires at least one face";
        return result;
    }

    auto candidate = std::make_shared<AndroidFontFamilyCatalog>();
    auto ownedFonts = std::make_shared<std::unordered_map<std::string, AndroidOwnedFontBlob>>();
    for (const AndroidFontManifestFace& face : manifest.faces) {
        AndroidTypefaceBlobRequest request;
        request.familyName = face.logicalFamily;
        request.typefaceName = face.logicalFamily;
        request.assetPath = face.assetPath;
        request.faceIndex = face.faceIndex;
        request.weight = face.weight;
        request.italic = face.italic;
        // Honor manifests that explicitly pin an older byte-derived identity.
        const bool contentPinned = face.expectedStableFontId.compare(0, 13, "android-font:") == 0;
        const bool lazySystem = !face.defaultSans && face.expectedStableFontId.empty() &&
            face.assetPath.compare(0, 12, "system-font/") == 0;
        AndroidOwnedFontBlob loaded = lazySystem ? runtime_.catalogFallback(request) : runtime_.load(request, contentPinned);
        if (!loaded.deferred && !loaded.ready()) {
            result.diagnostic = "font manifest asset failed: " + face.assetPath + ": " + loaded.diagnostic();
            return result;
        }
        if (!face.expectedStableFontId.empty() && face.expectedStableFontId != loaded.stableFontId) {
            result.diagnostic = "font manifest stable id mismatch: " + face.assetPath;
            return result;
        }
        std::string diagnostic;
        if (!candidate->registerFace(makeAndroidFontCatalogFace(loaded, face.scripts, face.locales, face.defaultSans, face.emoji), &diagnostic)) {
            result.diagnostic = "font manifest face rejected: " + diagnostic;
            return result;
        }
        (*ownedFonts)[loaded.stableFontId] = loaded;
        ++result.loadedFaceCount;
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (manifest.generation <= generation_) {
            result.publishedGeneration = generation_;
            result.diagnostic = "font catalog generation became stale during load";
            return result;
        }
        catalog_ = candidate;
        ownedFonts_ = ownedFonts;
        generation_ = manifest.generation;
        result.published = true;
        result.publishedGeneration = generation_;
    }
    const GenerationObserverNotification notification = generationObservers_.notify(result.publishedGeneration);
    result.observerNotificationSequence = notification.sequence;
    result.observerCount = notification.observerCount;
#if defined(DEBUG) && DEBUG
    result.diagnostic = "font catalog manifest published";
#endif
    return result;
}

AndroidFontCatalogSnapshot AndroidFontCatalogRegistry::snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    AndroidFontCatalogSnapshot value;
    value.generation = generation_;
    value.catalog = catalog_;
    value.ownedFonts = ownedFonts_;
    return value;
}

void AndroidFontCatalogRegistry::clear() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        catalog_.reset();
        ownedFonts_.reset();
        generation_ = 0;
    }
    generationObservers_.notify(0);
}

uint64_t AndroidFontCatalogRegistry::addGenerationObserver(GenerationObserver observer) {
    return generationObservers_.add(std::move(observer));
}

GenerationObserverRegistry::Subscription AndroidFontCatalogRegistry::subscribeGenerationObserver(GenerationObserver observer) {
    return generationObservers_.subscribe(std::move(observer));
}

void AndroidFontCatalogRegistry::removeGenerationObserver(uint64_t observerId) {
    generationObservers_.remove(observerId);
}

GenerationObserverNotification AndroidFontCatalogRegistry::lastGenerationNotification() const {
    return generationObservers_.lastNotification();
}

}
