//
//  UnicodeTextPreparation.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "UnicodeUtil.h"

#include <cstdint>
#include <string>
#include <vector>

namespace md {

enum class UnicodeScript {
    Unknown,
    Common,
    Latin,
    Han,
    Hebrew,
    Arabic,
    Devanagari,
    Emoji,
    Bengali,
    Tamil,
    Telugu,
    Thai,
    Malayalam
};

struct UnicodeTextSegment {
    int32_t codePoint = 0;
    size_t textStart = 0;
    size_t textEnd = 0;
    std::string category;
    UnicodeScript script = UnicodeScript::Unknown;
    bool valid = false;
};

struct UnicodeTextPreparationOptions {
    UnicodeNormalizationForm normalizationForm = UnicodeNormalizationForm::NFC;
    bool collectCodePointSegments = true;
};

struct UnicodeTextPreparationResult {
    std::string originalText;
    std::string normalizedText;
    UnicodeNormalizationForm normalizationForm = UnicodeNormalizationForm::NFC;
    std::vector<UnicodeTextSegment> segments;
    bool didNormalize = false;

    bool isReadyForBidiAndShaping() const;
};

class UnicodeTextPreparer final {
public:
    static const char* scriptName(UnicodeScript script);
    static UnicodeScript detectScript(int32_t codePoint);
    static UnicodeTextPreparationResult prepare(const std::string& text, const UnicodeTextPreparationOptions& options = UnicodeTextPreparationOptions());
};

}
