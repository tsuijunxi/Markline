//
//  UnicodeTextPreparation.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "UnicodeTextPreparation.h"

namespace md {

bool UnicodeTextPreparationResult::isReadyForBidiAndShaping() const {
    return !normalizedText.empty() && (segments.empty() || segments.front().textStart == 0);
}

const char* UnicodeTextPreparer::scriptName(UnicodeScript script) {
    switch (script) {
        case UnicodeScript::Unknown: return "Zzzz";
        case UnicodeScript::Common: return "Zyyy";
        case UnicodeScript::Latin: return "Latn";
        case UnicodeScript::Han: return "Hani";
        case UnicodeScript::Hebrew: return "Hebr";
        case UnicodeScript::Arabic: return "Arab";
        case UnicodeScript::Devanagari: return "Deva";
        case UnicodeScript::Emoji: return "Zsye";
    }
    return "Zzzz";
}

UnicodeScript UnicodeTextPreparer::detectScript(int32_t codePoint) {
    if ((codePoint >= 0x0041 && codePoint <= 0x005A) || (codePoint >= 0x0061 && codePoint <= 0x007A) || (codePoint >= 0x00C0 && codePoint <= 0x024F)) {
        return UnicodeScript::Latin;
    }
    if (codePoint >= 0x4E00 && codePoint <= 0x9FFF) return UnicodeScript::Han;
    if (codePoint >= 0x0590 && codePoint <= 0x05FF) return UnicodeScript::Hebrew;
    if (codePoint >= 0x0600 && codePoint <= 0x08FF) return UnicodeScript::Arabic;
    if (codePoint >= 0x0900 && codePoint <= 0x097F) return UnicodeScript::Devanagari;
    if (codePoint >= 0x1F300 && codePoint <= 0x1FAFF) return UnicodeScript::Emoji;
    if ((codePoint >= 0x0020 && codePoint <= 0x0040) || (codePoint >= 0x005B && codePoint <= 0x0060) || (codePoint >= 0x007B && codePoint <= 0x007E)) {
        return UnicodeScript::Common;
    }
    return UnicodeScript::Unknown;
}

UnicodeTextPreparationResult UnicodeTextPreparer::prepare(const std::string& text, const UnicodeTextPreparationOptions& options) {
    UnicodeTextPreparationResult result;
    result.originalText = text;
    result.normalizationForm = options.normalizationForm;
    result.normalizedText = normalizeUtf8(text, options.normalizationForm);
    result.didNormalize = result.normalizedText != text;

    if (!options.collectCodePointSegments) return result;

    std::vector<UnicodeCodePoint> codePoints = decodeUtf8(result.normalizedText);
    result.segments.reserve(codePoints.size());
    for (const auto& codePoint : codePoints) {
        UnicodeTextSegment segment;
        segment.codePoint = codePoint.value;
        segment.textStart = codePoint.offset;
        segment.textEnd = codePoint.offset + codePoint.length;
        segment.category = unicodeCategory(codePoint.value);
        segment.script = detectScript(codePoint.value);
        segment.valid = codePoint.valid;
        result.segments.push_back(segment);
    }
    return result;
}

}
