//
//  AndroidFontFamilyCatalog.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidFontFamilyCatalog.h"
#include "DiagnosticConfig.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>
#include <tuple>

namespace md {
namespace {

std::string normalizeToken(const std::string& value, bool locale) {
    size_t start = 0;
    while (start < value.size() && std::isspace(static_cast<unsigned char>(value[start]))) ++start;
    size_t end = value.size();
    while (end > start && std::isspace(static_cast<unsigned char>(value[end - 1]))) --end;
    std::string normalized;
    normalized.reserve(end - start);
    bool previousSpace = false;
    for (size_t i = start; i < end; ++i) {
        unsigned char byte = static_cast<unsigned char>(value[i]);
        if (locale && byte == '_') byte = '-';
        if (std::isspace(byte)) {
            if (!previousSpace) normalized.push_back(' ');
            previousSpace = true;
        } else {
            normalized.push_back(static_cast<char>(std::tolower(byte)));
            previousSpace = false;
        }
    }
    return normalized;
}

bool containsNormalized(const std::vector<std::string>& values, const std::string& target, bool locale) {
    if (target.empty()) return false;
    for (const std::string& value : values) {
        const std::string candidate = normalizeToken(value, locale);
        if (candidate == target) return true;
        if (locale && candidate.size() < target.size() && target.compare(0, candidate.size(), candidate) == 0 && target[candidate.size()] == '-') return true;
        if (locale && target.size() < candidate.size() && candidate.compare(0, target.size(), target) == 0 && candidate[target.size()] == '-') return true;
    }
    return false;
}

size_t preferredFamilyRank(const AndroidFontCatalogFace& face, const std::vector<std::string>& preferredFamilies) {
    const std::string family = AndroidFontFamilyCatalog::normalizeFamily(face.logicalFamily);
    for (size_t i = 0; i < preferredFamilies.size(); ++i) {
        if (family == AndroidFontFamilyCatalog::normalizeFamily(preferredFamilies[i])) return i;
    }
    return preferredFamilies.size();
}

bool isGenericSans(const std::string& family) {
    return family == "sans" || family == "sans-serif" || family == "system";
}

struct RankedFace {
    AndroidFontCatalogCandidate candidate;
    int tier = 0;
    size_t familyRank = 0;
    int styleDistance = 0;
};

}

bool AndroidFontCatalogResult::ready() const {
    return !candidates.empty();
}

std::string AndroidFontFamilyCatalog::normalizeFamily(const std::string& family) {
    return normalizeToken(family, false);
}

std::string AndroidFontFamilyCatalog::normalizeLocale(const std::string& locale) {
    return normalizeToken(locale, true);
}

std::string AndroidFontFamilyCatalog::normalizeScript(const std::string& script) {
    return normalizeToken(script, false);
}

bool AndroidFontFamilyCatalog::registerFace(AndroidFontCatalogFace face, std::string* diagnostic) {
    face.logicalFamily = normalizeFamily(face.logicalFamily);
    for (std::string& script : face.scripts) script = normalizeScript(script);
    for (std::string& locale : face.locales) locale = normalizeLocale(locale);
    std::sort(face.scripts.begin(), face.scripts.end());
    face.scripts.erase(std::unique(face.scripts.begin(), face.scripts.end()), face.scripts.end());
    std::sort(face.locales.begin(), face.locales.end());
    face.locales.erase(std::unique(face.locales.begin(), face.locales.end()), face.locales.end());

    if (face.logicalFamily.empty() || face.assetPath.empty() || face.stableFontId.empty()) {
        if (diagnostic) *diagnostic = "font face requires logical family, asset path, and stable font id";
        return false;
    }
    if (face.weight < 1 || face.weight > 1000) {
        if (diagnostic) *diagnostic = "font weight must be within 1..1000";
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    if (facesByStableId_.find(face.stableFontId) != facesByStableId_.end()) {
        if (diagnostic) *diagnostic = "duplicate stable font id";
        return false;
    }
    facesByStableId_.emplace(face.stableFontId, std::move(face));
    cachedResults_.clear();
    if (diagnostic) diagnostic->clear();
    return true;
}

AndroidFontCatalogResult AndroidFontFamilyCatalog::resolve(const AndroidFontCatalogRequest& request) const {
    return *resolveShared(request);
}

std::shared_ptr<const AndroidFontCatalogResult> AndroidFontFamilyCatalog::resolveShared(const AndroidFontCatalogRequest& request) const {
    // Hold the existing catalog lock through a miss so a concurrent registration
    // cannot publish a stale result after invalidating the cache.
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& cached : cachedResults_) {
        const auto& key = cached->request;
        if (key.weight == request.weight && key.italic == request.italic && key.emoji == request.emoji &&
            key.script == request.script && key.locale == request.locale && key.preferredFamilies == request.preferredFamilies) return cached;
    }
    auto retained = std::make_shared<AndroidFontCatalogResult>();
    auto& result = *retained;
    result.request = request;
    const std::string script = normalizeScript(request.script);
    const std::string locale = normalizeLocale(request.locale);
    const int requestedWeight = std::max(1, std::min(1000, request.weight));

    std::vector<AndroidFontCatalogFace> snapshot;
    snapshot.reserve(facesByStableId_.size());
    for (const auto& entry : facesByStableId_) snapshot.push_back(entry.second);

    std::string defaultSansFamily;
    for (const AndroidFontCatalogFace& face : snapshot) {
        if (face.defaultSans && !face.emoji && face.logicalFamily != "monospace" &&
            (defaultSansFamily.empty() || face.logicalFamily < defaultSansFamily)) defaultSansFamily = face.logicalFamily;
    }
    std::vector<std::string> preferredFamilies = request.preferredFamilies;
    bool genericSansRequested = false;
    bool monospaceRequested = false;
    for (std::string& family : preferredFamilies) {
        family = normalizeFamily(family);
        monospaceRequested = monospaceRequested || family == "monospace";
        if (isGenericSans(family)) {
            genericSansRequested = true;
            if (!defaultSansFamily.empty()) family = defaultSansFamily;
        }
    }

    std::vector<RankedFace> ranked;
    for (const AndroidFontCatalogFace& face : snapshot) {
        if (face.logicalFamily == "monospace" && !monospaceRequested) continue;
        RankedFace item;
        item.candidate.face = face;
        item.familyRank = preferredFamilyRank(face, preferredFamilies);
        item.candidate.preferredFamilyMatch = item.familyRank < request.preferredFamilies.size();
        item.candidate.scriptMatch = containsNormalized(face.scripts, script, false);
        item.candidate.localeMatch = containsNormalized(face.locales, locale, true);
        item.candidate.exactStyleMatch = face.weight == requestedWeight && face.italic == request.italic;
        item.styleDistance = std::abs(face.weight - requestedWeight) + (face.italic == request.italic ? 0 : 1001);

        const bool explicitScriptMismatch = !script.empty() && !face.scripts.empty() && !item.candidate.scriptMatch;
        if (item.candidate.preferredFamilyMatch && !explicitScriptMismatch) {
            const bool genericMatch = isGenericSans(normalizeFamily(request.preferredFamilies[item.familyRank]));
            item.tier = genericMatch && !item.candidate.exactStyleMatch ? 20 : 0;
            item.candidate.reason = item.candidate.exactStyleMatch ? AndroidFontMatchReason::PreferredFamilyExactStyle : AndroidFontMatchReason::PreferredFamilyNearestStyle;
        } else if (genericSansRequested && !face.emoji && item.candidate.scriptMatch && item.candidate.exactStyleMatch) {
            // Use an actual proportional bold/italic face before approximating
            // a generic sans request with the default family's regular face.
            item.tier = 10;
            item.candidate.reason = item.candidate.localeMatch ? AndroidFontMatchReason::LocaleScriptFallback : AndroidFontMatchReason::ScriptFallback;
        } else if (item.candidate.localeMatch && (script.empty() || item.candidate.scriptMatch)) {
            item.tier = 100;
            item.candidate.reason = AndroidFontMatchReason::LocaleScriptFallback;
        } else if (item.candidate.scriptMatch) {
            item.tier = 200;
            item.candidate.reason = AndroidFontMatchReason::ScriptFallback;
        } else if (face.defaultSans) {
            item.tier = 300;
            item.candidate.reason = AndroidFontMatchReason::DefaultSansFallback;
        } else {
            item.tier = 400;
            item.candidate.reason = AndroidFontMatchReason::CatalogLastResort;
        }
        // Script runs can include punctuation absent from their preferred font class.
        // Keep the other class as a last resort and let cmap coverage decide.
        if (face.emoji != request.emoji) item.tier += 500;
        ranked.push_back(std::move(item));
    }

    std::sort(ranked.begin(), ranked.end(), [](const RankedFace& lhs, const RankedFace& rhs) {
        return std::tie(lhs.tier, lhs.familyRank, lhs.styleDistance, lhs.candidate.face.logicalFamily, lhs.candidate.face.assetPath,
                               lhs.candidate.face.faceIndex, lhs.candidate.face.stableFontId) <
               std::tie(rhs.tier, rhs.familyRank, rhs.styleDistance, rhs.candidate.face.logicalFamily, rhs.candidate.face.assetPath,
                               rhs.candidate.face.faceIndex, rhs.candidate.face.stableFontId);
    });
    for (RankedFace& item : ranked) result.candidates.push_back(std::move(item.candidate));
    if (!result.ready()) result.diagnostic = request.emoji ? "no emoji font registered" : "no text font registered";
    else MARKLINE_DIAGNOSTIC(result.diagnostic = "ordered font candidates resolved");
    constexpr size_t maxCachedRequests = 16;
    if (cachedResults_.size() == maxCachedRequests) cachedResults_.erase(cachedResults_.begin());
    cachedResults_.push_back(retained);
    return retained;
}

size_t AndroidFontFamilyCatalog::faceCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return facesByStableId_.size();
}

void AndroidFontFamilyCatalog::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    facesByStableId_.clear();
    cachedResults_.clear();
}

}
