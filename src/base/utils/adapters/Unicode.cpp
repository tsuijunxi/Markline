//
//  Unicode.cpp
//  Markline
//
//  Created by tsuijunxi on 09/21/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "Unicode.h"
#include "../../thirdparty/utf8proc/utf8proc.h"
#include <cstdlib>

namespace md { namespace adapters {

std::string normalizeUtf8(const std::string& text, bool compatibility, bool foldCase) {
    if (text.empty()) return {};
    const auto* input = reinterpret_cast<const utf8proc_uint8_t*>(text.data());
    utf8proc_uint8_t* normalized = nullptr;
    const auto options = static_cast<utf8proc_option_t>(UTF8PROC_STABLE | UTF8PROC_COMPOSE | (compatibility ? UTF8PROC_COMPAT : 0) | (foldCase ? UTF8PROC_CASEFOLD : 0));
    const auto length = utf8proc_map(input, static_cast<utf8proc_ssize_t>(text.size()), &normalized, options);
    if (length < 0 || !normalized) return text;
    std::string result(reinterpret_cast<const char*>(normalized), static_cast<size_t>(length));
    std::free(normalized);
    return result;
}

int singleScalarUtf16Length(const std::string& text) {
    if (text.empty() || text.size() > 4) return 0;
    utf8proc_int32_t value = -1;
    const auto length = utf8proc_iterate(reinterpret_cast<const utf8proc_uint8_t*>(text.data()), static_cast<utf8proc_ssize_t>(text.size()), &value);
    return length == static_cast<utf8proc_ssize_t>(text.size()) ? (value > 0xffff ? 2 : 1) : 0;
}

std::vector<UnicodeCodePoint> decodeUtf8(const std::string& text) {
    std::vector<UnicodeCodePoint> result;
    const auto* input = reinterpret_cast<const utf8proc_uint8_t*>(text.data());
    for (size_t offset = 0; offset < text.size();) {
        utf8proc_int32_t value = -1;
        const auto length = utf8proc_iterate(input + offset, static_cast<utf8proc_ssize_t>(text.size() - offset), &value);
        if (length < 0) {
            result.push_back({0xFFFD, offset, 1, false});
            ++offset;
        } else {
            result.push_back({value, offset, static_cast<size_t>(length), true});
            offset += static_cast<size_t>(length);
        }
    }
    return result;
}

bool encodeUtf8(int32_t codePoint, std::string& output) {
    if (!validCodePoint(codePoint)) return false;
    utf8proc_uint8_t buffer[4] = {};
    const auto length = utf8proc_encode_char(codePoint, buffer);
    if (length <= 0) return false;
    output.append(reinterpret_cast<const char*>(buffer), static_cast<size_t>(length));
    return true;
}

bool validCodePoint(int32_t codePoint) { return utf8proc_codepoint_valid(codePoint) != 0; }
int charWidth(int32_t codePoint) { return utf8proc_charwidth(codePoint); }
std::string category(int32_t codePoint) {
    const char* value = utf8proc_category_string(codePoint);
    return value ? std::string(value) : std::string();
}
bool graphemeBreak(int32_t left, int32_t right) { return utf8proc_grapheme_break(left, right) != 0; }
const char* version() { return utf8proc_version(); }
const char* unicodeVersion() { return utf8proc_unicode_version(); }

}}
