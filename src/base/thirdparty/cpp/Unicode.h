#pragma once

#include "UnicodeUtil.h"

#include <cstdint>
#include <string>
#include <vector>

namespace md { namespace thirdparty {

std::vector<UnicodeCodePoint> decodeUtf8(const std::string& text);
std::string normalizeUtf8(const std::string& text, bool compatibility, bool foldCase = false);
bool encodeUtf8(int32_t codePoint, std::string& output);
bool validCodePoint(int32_t codePoint);
int charWidth(int32_t codePoint);
std::string category(int32_t codePoint);
bool graphemeBreak(int32_t leftCodePoint, int32_t rightCodePoint);
const char* version();
const char* unicodeVersion();

}}
