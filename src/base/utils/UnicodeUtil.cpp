//
//  UnicodeUtil.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "UnicodeUtil.h"

#include "Unicode.h"

namespace md {

std::string normalizeUtf8(const std::string& input, UnicodeNormalizationForm form) {
    if (form == UnicodeNormalizationForm::None) return input;
    return adapters::normalizeUtf8(input, form == UnicodeNormalizationForm::NFKC);
}

std::string caseFoldUtf8(const std::string& input) {
    return adapters::normalizeUtf8(input, false, true);
}

std::vector<UnicodeCodePoint> decodeUtf8(const std::string& input) {
    return adapters::decodeUtf8(input);
}

int singleScalarUtf16Length(const std::string& input) { return adapters::singleScalarUtf16Length(input); }

bool appendUtf8(int32_t codePoint, std::string& output) {
    return adapters::encodeUtf8(codePoint, output);
}

std::string encodeUtf8(int32_t codePoint) {
    std::string output;
    appendUtf8(codePoint, output);
    return output;
}

bool isValidCodePoint(int32_t codePoint) { return adapters::validCodePoint(codePoint); }
int charWidth(int32_t codePoint) { return adapters::charWidth(codePoint); }
bool isGraphemeBreak(int32_t left, int32_t right) { return adapters::graphemeBreak(left, right); }

std::string unicodeCategory(int32_t codePoint) {
    return adapters::category(codePoint);
}

const char* utf8procVersion() { return adapters::version(); }
const char* unicodeDataVersion() { return adapters::unicodeVersion(); }

}
