//
//  ScriptLanguageResolver.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "InlineItem.h"
#include "TextShaper.h"
#include "UnicodeTextPreparation.h"

#include <string>
#include <vector>

namespace md {

struct ScriptLanguageRun {
    UnicodeScript script = UnicodeScript::Unknown;
    std::string language;
    size_t textStart = 0;
    size_t textEnd = 0;
    SourceRange sourceRange;

    bool isEmpty() const;
};

struct ScriptLanguageResolveOptions {
    std::string defaultLanguage;
    std::string latinLanguage = "en";
    std::string hanLanguage = "zh-Hans";
    std::string arabicLanguage = "ar";
    std::string hebrewLanguage = "he";
    std::string devanagariLanguage = "hi";
    std::string emojiLanguage = "und-Zsye";
    bool keepCommonWithPreviousScript = true;
};

class ScriptLanguageResolver final {
public:
    static std::string languageFor(UnicodeScript script, const ScriptLanguageResolveOptions& options = ScriptLanguageResolveOptions());
    static std::vector<ScriptLanguageRun> resolveRuns(const InlineItem& item, const ScriptLanguageResolveOptions& options = ScriptLanguageResolveOptions());
    static ScriptLanguageRun resolveDominant(const InlineItem& item, const ScriptLanguageResolveOptions& options = ScriptLanguageResolveOptions());
    static TextShaperOptions apply(const TextShaperOptions& options, const ScriptLanguageRun& languageRun);
};

}
