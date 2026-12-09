//
//  UnicodeUtil.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

//
//  UnicodeUtil.h
//  Markline
//

#ifndef UnicodeUtil_h
#define UnicodeUtil_h

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace md {

enum class UnicodeNormalizationForm {
    None,
    NFC,
    NFKC
};

struct UnicodeCodePoint {
    int32_t value = 0;
    size_t offset = 0;
    size_t length = 0;
    bool valid = false;
};

std::vector<UnicodeCodePoint> decodeUtf8(const std::string& input);
// Returns the UTF-16 length of one valid scalar, or 0 for empty/multiple/invalid input.
int singleScalarUtf16Length(const std::string& input);
std::string normalizeUtf8(const std::string& input, UnicodeNormalizationForm form);
std::string caseFoldUtf8(const std::string& input);
bool appendUtf8(int32_t codePoint, std::string& output);
std::string encodeUtf8(int32_t codePoint);
bool isValidCodePoint(int32_t codePoint);
int charWidth(int32_t codePoint);
bool isGraphemeBreak(int32_t leftCodePoint, int32_t rightCodePoint);
std::string unicodeCategory(int32_t codePoint);
const char* utf8procVersion();
const char* unicodeDataVersion();

}

#endif
