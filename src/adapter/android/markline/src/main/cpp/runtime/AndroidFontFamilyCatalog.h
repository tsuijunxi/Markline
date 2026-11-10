//
//  AndroidFontFamilyCatalog.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace md {

struct AndroidFontCatalogFace {
    std::string logicalFamily;
    std::string assetPath;
    std::string stableFontId;
    unsigned int faceIndex = 0;
    int weight = 400;
    bool italic = false;
    bool defaultSans = false;
    bool emoji = false;
    std::vector<std::string> scripts;
    std::vector<std::string> locales;
};

struct AndroidFontCatalogRequest {
    std::vector<std::string> preferredFamilies;
    std::string script;
    std::string locale;
    int weight = 400;
    bool italic = false;
    bool emoji = false;
};

enum class AndroidFontMatchReason {
    None,
    PreferredFamilyExactStyle,
    PreferredFamilyNearestStyle,
    LocaleScriptFallback,
    ScriptFallback,
    DefaultSansFallback,
    CatalogLastResort
};

struct AndroidFontCatalogCandidate {
    AndroidFontCatalogFace face;
    bool preferredFamilyMatch = false;
    bool scriptMatch = false;
    bool localeMatch = false;
    bool exactStyleMatch = false;
    AndroidFontMatchReason reason = AndroidFontMatchReason::None;
};

struct AndroidFontCatalogResult {
    AndroidFontCatalogRequest request;
    std::vector<AndroidFontCatalogCandidate> candidates;
    std::string diagnostic;

    bool ready() const;
};

class AndroidFontFamilyCatalog {
public:
    static std::string normalizeFamily(const std::string& family);
    static std::string normalizeLocale(const std::string& locale);
    static std::string normalizeScript(const std::string& script);

    bool registerFace(AndroidFontCatalogFace face, std::string* diagnostic = nullptr);
    AndroidFontCatalogResult resolve(const AndroidFontCatalogRequest& request) const;
    size_t faceCount() const;
    void clear();

private:
    mutable std::mutex mutex_;
    std::unordered_map<std::string, AndroidFontCatalogFace> facesByStableId_;
};

}
