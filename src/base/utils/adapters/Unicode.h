//
//  Unicode.h
//  Markline
//
//  Created by tsuijunxi on 09/21/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "UnicodeUtil.h"

#include <cstdint>
#include <string>
#include <vector>

namespace md { namespace adapters {

std::vector<UnicodeCodePoint> decodeUtf8(const std::string& text);
// Returns 1 or 2 only when the complete input is exactly one valid scalar.
int singleScalarUtf16Length(const std::string& text);
std::string normalizeUtf8(const std::string& text, bool compatibility, bool foldCase = false);
bool encodeUtf8(int32_t codePoint, std::string& output);
bool validCodePoint(int32_t codePoint);
int charWidth(int32_t codePoint);
std::string category(int32_t codePoint);
bool graphemeBreak(int32_t leftCodePoint, int32_t rightCodePoint);
const char* version();
const char* unicodeVersion();

}}
