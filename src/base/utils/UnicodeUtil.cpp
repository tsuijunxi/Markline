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
    return thirdparty::normalizeUtf8(input, form == UnicodeNormalizationForm::NFKC);
}

std::string caseFoldUtf8(const std::string& input) {
    return thirdparty::normalizeUtf8(input, false, true);
}

std::vector<UnicodeCodePoint> decodeUtf8(const std::string& input) {
    return thirdparty::decodeUtf8(input);
}

bool appendUtf8(int32_t codePoint, std::string& output) {
    return thirdparty::encodeUtf8(codePoint, output);
}

std::string encodeUtf8(int32_t codePoint) {
    std::string output;
    appendUtf8(codePoint, output);
    return output;
}

bool isValidCodePoint(int32_t codePoint) { return thirdparty::validCodePoint(codePoint); }
int charWidth(int32_t codePoint) { return thirdparty::charWidth(codePoint); }
bool isGraphemeBreak(int32_t left, int32_t right) { return thirdparty::graphemeBreak(left, right); }

std::string unicodeCategory(int32_t codePoint) {
    return thirdparty::category(codePoint);
}

const char* utf8procVersion() { return thirdparty::version(); }
const char* unicodeDataVersion() { return thirdparty::unicodeVersion(); }

}
