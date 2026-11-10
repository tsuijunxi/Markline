//
//  AndroidFontFallbackResolver.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidFontFallbackResolver.h"

#include <sstream>
#include <utility>

namespace md {

bool AndroidFontFallbackResolution::ready() const {
    return selectedFont.ready() && selectedReason != AndroidFontMatchReason::None;
}

AndroidFontFallbackResolver::AndroidFontFallbackResolver(std::shared_ptr<const AndroidFontFamilyCatalog> catalog, std::shared_ptr<const std::unordered_map<std::string, AndroidOwnedFontBlob>> fonts, AndroidAssetFontProviderRuntime& runtime, AndroidOwnedFontCoverage coverage)
    : catalog_(std::move(catalog)), fonts_(std::move(fonts)), runtime_(runtime), coverage_(std::move(coverage)) {}

AndroidFontFallbackResolution AndroidFontFallbackResolver::resolve(const AndroidFontCatalogRequest& request, int32_t codePoint) const {
    AndroidFontFallbackResolution result;
    result.request = request;
    result.codePoint = codePoint;
    if (codePoint < 0 || codePoint > 0x10ffff || (codePoint >= 0xd800 && codePoint <= 0xdfff)) {
        result.failureKind = AndroidFontFallbackFailureKind::InvalidScalar;
        result.diagnostic = "invalid Unicode scalar";
        return result;
    }

    if (!catalog_) {
        result.failureKind = AndroidFontFallbackFailureKind::CatalogUnavailable;
        result.diagnostic = "font catalog unavailable";
        return result;
    }
    const AndroidFontCatalogResult catalogResult = catalog_->resolve(request);
    if (!catalogResult.ready()) {
        result.failureKind = AndroidFontFallbackFailureKind::CatalogUnavailable;
        result.diagnostic = catalogResult.diagnostic;
        return result;
    }

    bool loadedAny = false;
    bool identityMatchedAny = false;
    for (const AndroidFontCatalogCandidate& candidate : catalogResult.candidates) {
        AndroidFontFallbackAttempt attempt;
        attempt.candidate = candidate;
        AndroidTypefaceBlobRequest blobRequest;
        blobRequest.familyName = candidate.face.logicalFamily;
        blobRequest.typefaceName = candidate.face.logicalFamily;
        blobRequest.assetPath = candidate.face.assetPath;
        blobRequest.typefaceIdentity = candidate.face.stableFontId;
        blobRequest.faceIndex = candidate.face.faceIndex;
        blobRequest.weight = candidate.face.weight;
        blobRequest.italic = candidate.face.italic;
        blobRequest.language = request.locale;
        const AndroidOwnedFontBlob* retained = nullptr;
        if (fonts_) {
            const auto found = fonts_->find(candidate.face.stableFontId);
            if (found != fonts_->end()) retained = &found->second;
        }
        if (retained) {
            attempt.font = *retained;
        } else {
            attempt.font = runtime_.load(blobRequest);
        }
        attempt.loaded = attempt.font.ready();
        loadedAny = loadedAny || attempt.loaded;
        if (!attempt.loaded) {
            attempt.diagnostic = attempt.font.diagnostic;
            result.attempts.push_back(std::move(attempt));
            continue;
        }
        attempt.stableIdentityMatched = attempt.font.stableFontId == candidate.face.stableFontId;
        identityMatchedAny = identityMatchedAny || attempt.stableIdentityMatched;
        if (!attempt.stableIdentityMatched) {
            attempt.diagnostic = "catalog stable font id does not match loaded asset content";
            result.attempts.push_back(std::move(attempt));
            continue;
        }
        attempt.covered = coverage_ ? coverage_(attempt.font, codePoint) : runtime_.covers(attempt.font, codePoint);
        attempt.diagnostic = attempt.covered ? "font cmap covers scalar" : "font cmap misses scalar";
        result.attempts.push_back(std::move(attempt));
        if (result.attempts.back().covered) {
            result.selectedFont = result.attempts.back().font;
            result.selectedReason = candidate.reason;
            result.failureKind = AndroidFontFallbackFailureKind::None;
            result.diagnostic = "font fallback resolved";
            return result;
        }
    }
    result.failureKind = !loadedAny ? AndroidFontFallbackFailureKind::AssetLoadFailed :
                         !identityMatchedAny ? AndroidFontFallbackFailureKind::StableIdentityMismatch :
                                               AndroidFontFallbackFailureKind::CoverageMissing;
    result.diagnostic = "no loaded catalog font covers scalar";
    return result;
}

AndroidFontCatalogFace makeAndroidFontCatalogFace(const AndroidOwnedFontBlob& font, std::vector<std::string> scripts, std::vector<std::string> locales, bool defaultSans, bool emoji) {
    AndroidFontCatalogFace face;
    if (!font.ready()) return face;
    face.logicalFamily = font.request.familyName.empty() ? font.request.typefaceName : font.request.familyName;
    face.assetPath = font.request.assetPath;
    face.stableFontId = font.stableFontId;
    face.faceIndex = font.faceIndex;
    face.weight = font.request.weight;
    face.italic = font.request.italic;
    face.defaultSans = defaultSans;
    face.emoji = emoji;
    face.scripts = std::move(scripts);
    face.locales = std::move(locales);
    return face;
}

}
