//
//  AndroidFontFallbackResolver.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidFontFallbackResolver.h"

#include <algorithm>
#include <sstream>
#include <utility>

namespace md {

const AndroidOwnedFontBlob& AndroidFontFallbackResolution::selectedFont() const {
    if (selectedAttempt < attempts.size()) return attempts[selectedAttempt].font;
    static const AndroidOwnedFontBlob empty;
    return empty;
}

bool AndroidFontFallbackResolution::ready() const {
    return selectedFont().ready() && selectedReason != AndroidFontMatchReason::None;
}

AndroidFontFallbackResolver::AndroidFontFallbackResolver(std::shared_ptr<const AndroidFontFamilyCatalog> catalog, std::shared_ptr<const std::unordered_map<std::string, AndroidOwnedFontBlob>> fonts, AndroidAssetFontProviderRuntime& runtime, AndroidOwnedFontCoverage coverage)
    : catalog_(std::move(catalog)), fonts_(std::move(fonts)), runtime_(runtime), coverage_(std::move(coverage)) {}

AndroidFontFallbackResolver::RetainedCandidates AndroidFontFallbackResolver::retainedCandidates(const AndroidFontCatalogRequest& request) const {
    RetainedCandidates result;
    if (!catalog_ || !fonts_ || coverage_) return result;
    const auto candidates = catalog_->resolveShared(request);
    result.reserve(candidates->candidates.size());
    for (const auto& candidate : candidates->candidates) {
        const auto found = fonts_->find(candidate.face.stableFontId);
        if (found == fonts_->end() || (!found->second.deferred && !found->second.ready()) || found->second.stableFontId != candidate.face.stableFontId) {
            // Preserve the diagnostic fallback boundary: a covered earlier font
            // can still succeed, but never skip a missing/mismatched candidate.
            result.push_back(nullptr);
            break;
        }
        result.push_back(&found->second);
    }
    return result;
}

const AndroidOwnedFontBlob* AndroidFontFallbackResolver::resolveRetained(const RetainedCandidates& candidates, int32_t codePoint) const {
    if (coverage_ || codePoint < 0 || codePoint > 0x10ffff || (codePoint >= 0xd800 && codePoint <= 0xdfff)) return nullptr;
    for (const auto* font : candidates) {
        if (!font) return nullptr;
        const auto& resolved = font->materialized();
        if (!resolved.ready()) return nullptr;
        if (runtime_.covers(resolved, codePoint)) return &resolved;
    }
    return nullptr;
}

const AndroidOwnedFontBlob* AndroidFontFallbackResolver::resolveRetained(const AndroidFontCatalogRequest& request, int32_t codePoint) const {
    return resolveRetained(retainedCandidates(request), codePoint);
}

const char* AndroidFontFallbackAttempt::diagnostic() const {
    if (!loaded) return font.diagnostic();
    if (!stableIdentityMatched) return "catalog stable font id does not match loaded asset content";
    if (!covered) return "font cmap misses scalar";
#if defined(DEBUG) && DEBUG
    return "font cmap covers scalar";
#else
    return "";
#endif
}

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
    const auto catalogResult = catalog_->resolveShared(request);
    if (!catalogResult->ready()) {
        result.failureKind = AndroidFontFallbackFailureKind::CatalogUnavailable;
        result.diagnostic = catalogResult->diagnostic;
        return result;
    }

    bool loadedAny = false;
    bool identityMatchedAny = false;
    for (const AndroidFontCatalogCandidate& candidate : catalogResult->candidates) {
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
            attempt.font = retained->materialized();
        } else {
            attempt.font = runtime_.load(blobRequest);
        }
        attempt.loaded = attempt.font.ready();
        loadedAny = loadedAny || attempt.loaded;
        if (!attempt.loaded) {
            result.attempts.push_back(std::move(attempt));
            continue;
        }
        attempt.stableIdentityMatched = attempt.font.stableFontId == candidate.face.stableFontId;
        identityMatchedAny = identityMatchedAny || attempt.stableIdentityMatched;
        if (!attempt.stableIdentityMatched) {
            result.attempts.push_back(std::move(attempt));
            continue;
        }
        attempt.covered = coverage_ ? coverage_(attempt.font, codePoint) : runtime_.covers(attempt.font, codePoint);
        result.attempts.push_back(std::move(attempt));
        if (result.attempts.back().covered) {
            result.selectedAttempt = result.attempts.size() - 1;
            result.selectedReason = candidate.reason;
            result.failureKind = AndroidFontFallbackFailureKind::None;
#if defined(DEBUG) && DEBUG
            result.diagnostic = "font fallback resolved";
#endif
            return result;
        }
    }
    const bool allLoaded = loadedAny && std::all_of(result.attempts.begin(), result.attempts.end(),
        [](const AndroidFontFallbackAttempt& attempt) { return attempt.loaded; });
    const bool allIdentitiesMatched = identityMatchedAny && std::all_of(result.attempts.begin(), result.attempts.end(),
        [](const AndroidFontFallbackAttempt& attempt) { return attempt.stableIdentityMatched; });
    if (allLoaded && allIdentitiesMatched) {
        // A valid uncovered scalar is content, not a broken font provider. Prefer a text
        // face so its .notdef has visible geometry instead of an empty color-font glyph.
        auto missingFace = std::find_if(result.attempts.begin(), result.attempts.end(),
            [](const AndroidFontFallbackAttempt& attempt) { return attempt.candidate.face.defaultSans && !attempt.candidate.face.emoji; });
        if (missingFace == result.attempts.end()) {
            missingFace = std::find_if(result.attempts.begin(), result.attempts.end(),
                [](const AndroidFontFallbackAttempt& attempt) { return !attempt.candidate.face.emoji; });
        }
        if (missingFace != result.attempts.end()) {
            result.selectedAttempt = static_cast<size_t>(missingFace - result.attempts.begin());
            result.selectedReason = AndroidFontMatchReason::CatalogLastResort;
            result.usedNotdefFallback = true;
            result.diagnostic = "valid uncovered scalar uses the text font's .notdef glyph";
            return result;
        }
    }
    result.failureKind = !allLoaded ? AndroidFontFallbackFailureKind::AssetLoadFailed :
                         !allIdentitiesMatched ? AndroidFontFallbackFailureKind::StableIdentityMismatch :
                                                 AndroidFontFallbackFailureKind::CoverageMissing;
    result.diagnostic = "no loaded catalog font covers scalar";
    return result;
}

AndroidFontCatalogFace makeAndroidFontCatalogFace(const AndroidOwnedFontBlob& font, std::vector<std::string> scripts, std::vector<std::string> locales, bool defaultSans, bool emoji) {
    AndroidFontCatalogFace face;
    if (!font.deferred && !font.ready()) return face;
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
