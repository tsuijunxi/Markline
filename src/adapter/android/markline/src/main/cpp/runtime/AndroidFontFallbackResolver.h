//
//  AndroidFontFallbackResolver.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "AndroidAssetFontProviderRuntime.h"
#include "AndroidFontFamilyCatalog.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>

namespace md {

enum class AndroidFontFallbackFailureKind {
    None,
    InvalidScalar,
    CatalogUnavailable,
    AssetLoadFailed,
    StableIdentityMismatch,
    CoverageMissing
};

using AndroidOwnedFontCoverage = std::function<bool(const AndroidOwnedFontBlob&, int32_t)>;

struct AndroidFontFallbackAttempt {
    AndroidFontCatalogCandidate candidate;
    AndroidOwnedFontBlob font;
    bool loaded = false;
    bool stableIdentityMatched = false;
    bool covered = false;
    const char* diagnostic() const;
};

struct AndroidFontFallbackResolution {
    AndroidFontCatalogRequest request;
    int32_t codePoint = 0;
    std::vector<AndroidFontFallbackAttempt> attempts;
    size_t selectedAttempt = std::numeric_limits<size_t>::max();
    AndroidFontMatchReason selectedReason = AndroidFontMatchReason::None;
    std::string diagnostic;
    AndroidFontFallbackFailureKind failureKind = AndroidFontFallbackFailureKind::None;
    bool usedNotdefFallback = false;

    // Borrows this result's owned attempt; retain the result while using it.
    const AndroidOwnedFontBlob& selectedFont() const;
    bool ready() const;
};

class AndroidFontFallbackResolver {
public:
    AndroidFontFallbackResolver(std::shared_ptr<const AndroidFontFamilyCatalog> catalog, std::shared_ptr<const std::unordered_map<std::string, AndroidOwnedFontBlob>> fonts, AndroidAssetFontProviderRuntime& runtime, AndroidOwnedFontCoverage coverage = AndroidOwnedFontCoverage());

    // Bind catalog order and font identities once per style/script run. Borrowed
    // pointers stay valid while this resolver's immutable font snapshot is alive.
    using RetainedCandidates = std::vector<const AndroidOwnedFontBlob*>;
    RetainedCandidates retainedCandidates(const AndroidFontCatalogRequest& request) const;
    const AndroidOwnedFontBlob* resolveRetained(const RetainedCandidates& candidates, int32_t codePoint) const;

    // Borrowed from this resolver's immutable font snapshot. Null requests the
    // diagnostic/load/notdef path through resolve(); injected coverage stays there.
    const AndroidOwnedFontBlob* resolveRetained(const AndroidFontCatalogRequest& request, int32_t codePoint) const;

    AndroidFontFallbackResolution resolve(const AndroidFontCatalogRequest& request, int32_t codePoint) const;

private:
    std::shared_ptr<const AndroidFontFamilyCatalog> catalog_;
    std::shared_ptr<const std::unordered_map<std::string, AndroidOwnedFontBlob>> fonts_;
    AndroidAssetFontProviderRuntime& runtime_;
    AndroidOwnedFontCoverage coverage_;
};

AndroidFontCatalogFace makeAndroidFontCatalogFace(const AndroidOwnedFontBlob& font, std::vector<std::string> scripts, std::vector<std::string> locales, bool defaultSans = false, bool emoji = false);

}
