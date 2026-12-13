//
//  ScriptLanguageResolver.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ScriptLanguageResolver.h"

#include <algorithm>
#include <map>
#include <sstream>

namespace md {

bool ScriptLanguageRun::isEmpty() const {
    return textStart >= textEnd;
}

std::string ScriptLanguageResolver::languageFor(UnicodeScript script, const ScriptLanguageResolveOptions& options) {
    switch (script) {
        case UnicodeScript::Latin: return options.latinLanguage.empty() ? options.defaultLanguage : options.latinLanguage;
        case UnicodeScript::Han: return options.hanLanguage.empty() ? options.defaultLanguage : options.hanLanguage;
        case UnicodeScript::Arabic: return options.arabicLanguage.empty() ? options.defaultLanguage : options.arabicLanguage;
        case UnicodeScript::Hebrew: return options.hebrewLanguage.empty() ? options.defaultLanguage : options.hebrewLanguage;
        case UnicodeScript::Devanagari: return options.devanagariLanguage.empty() ? options.defaultLanguage : options.devanagariLanguage;
        case UnicodeScript::Bengali: return "bn";
        case UnicodeScript::Tamil: return "ta";
        case UnicodeScript::Telugu: return "te";
        case UnicodeScript::Thai: return "th";
        case UnicodeScript::Malayalam: return "ml";
        case UnicodeScript::Emoji: return options.emojiLanguage.empty() ? options.defaultLanguage : options.emojiLanguage;
        case UnicodeScript::Common:
        case UnicodeScript::Unknown:
            return options.defaultLanguage;
    }
    return options.defaultLanguage;
}

static bool isNeutralScript(UnicodeScript script) {
    return script == UnicodeScript::Common || script == UnicodeScript::Unknown;
}

static void appendRun(std::vector<ScriptLanguageRun>& runs, UnicodeScript script, size_t textStart, size_t textEnd, const InlineItem& item,
                      const ScriptLanguageResolveOptions& options) {
    if (textStart >= textEnd) return;
    ScriptLanguageRun run;
    run.script = script;
    run.language = ScriptLanguageResolver::languageFor(script, options);
    run.textStart = textStart;
    run.textEnd = textEnd;
    run.sourceRange = item.sourceRangeForTextRange(textStart, textEnd);
    runs.push_back(run);
}

std::vector<ScriptLanguageRun> ScriptLanguageResolver::resolveRuns(const InlineItem& item, const ScriptLanguageResolveOptions& options) {
    std::vector<ScriptLanguageRun> runs;
    if (item.type != InlineItemType::TextRun || item.text.empty()) return runs;

    UnicodeTextPreparationOptions preparationOptions;
    preparationOptions.normalizationForm = UnicodeNormalizationForm::None;
    UnicodeTextPreparationResult prepared = UnicodeTextPreparer::prepare(item.text, preparationOptions);
    if (prepared.segments.empty()) return runs;

    UnicodeScript currentScript = prepared.segments.front().script;
    size_t currentStart = prepared.segments.front().textStart;
    for (const auto& segment : prepared.segments) {
        UnicodeScript nextScript = segment.script;
        if (options.keepCommonWithPreviousScript && isNeutralScript(nextScript) &&
            (!runs.empty() || !isNeutralScript(currentScript))) {
            const int32_t scalar = segment.codePoint;
            const bool emojiControl = scalar == 0x200C || scalar == 0x200D ||
                (scalar >= 0xFE00 && scalar <= 0xFE0F) ||
                (scalar >= 0xE0100 && scalar <= 0xE01EF) ||
                (scalar >= 0xE0020 && scalar <= 0xE007F);
            // Keep emoji controls with the base, but use text fonts for following
            // spaces/punctuation; color fonts can give spaces a full emoji advance.
            nextScript = currentScript == UnicodeScript::Emoji && !emojiControl
                ? UnicodeScript::Common : currentScript;
        }
        if (nextScript != currentScript) {
            appendRun(runs, currentScript, currentStart, segment.textStart, item, options);
            currentScript = nextScript;
            currentStart = segment.textStart;
        }
    }
    appendRun(runs, currentScript, currentStart, prepared.normalizedText.size(), item, options);
    return runs;
}

ScriptLanguageRun ScriptLanguageResolver::resolveDominant(const InlineItem& item, const ScriptLanguageResolveOptions& options) {
    std::vector<ScriptLanguageRun> runs = resolveRuns(item, options);
    if (runs.empty()) return ScriptLanguageRun();

    std::map<UnicodeScript, size_t> byteCounts;
    for (const auto& run : runs) {
        if (isNeutralScript(run.script)) continue;
        byteCounts[run.script] += run.textEnd - run.textStart;
    }
    if (byteCounts.empty()) return runs.front();

    UnicodeScript dominant = byteCounts.begin()->first;
    size_t maxBytes = byteCounts.begin()->second;
    for (const auto& itemCount : byteCounts) {
        if (itemCount.second > maxBytes) {
            dominant = itemCount.first;
            maxBytes = itemCount.second;
        }
    }

    ScriptLanguageRun result;
    result.script = dominant;
    result.language = languageFor(dominant, options);
    result.textStart = 0;
    result.textEnd = item.text.size();
    result.sourceRange = item.sourceRange;
    return result;
}

TextShaperOptions ScriptLanguageResolver::apply(const TextShaperOptions& options, const ScriptLanguageRun& languageRun) {
    TextShaperOptions resolved = options;
    if (!languageRun.language.empty()) {
        resolved.language = languageRun.language;
    }
    return resolved;
}

}
