//
//  CacheKeyFormatting.h
//  Markline
//
//  Created by tsuijunxi on 12/09/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

// Internal cache-key formatting; C++14, without stream or locale state.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>

namespace md {
namespace cachekey {

inline void appendHex(std::string& output, uint64_t value, size_t minimumDigits = 1) {
    constexpr char digits[] = "0123456789abcdef";
    char buffer[16];
    char* const end = buffer + sizeof(buffer);
    char* first = end;
    do {
        *--first = digits[value & 15];
        value >>= 4;
    } while (value);
    while (first != buffer && static_cast<size_t>(end - first) < minimumDigits) *--first = '0';
    output.append(first, static_cast<size_t>(end - first));
}

// Keys compare exact double values, not rounded decimal text. This process-local
// encoding deliberately preserves signed zero and all mantissa bits. Copy via
// memcpy to avoid aliasing; emit digits numerically so host byte order is irrelevant.
inline void appendDouble(std::string& output, double value) {
    static_assert(sizeof(double) == sizeof(uint64_t) && std::numeric_limits<double>::is_iec559,
                  "cache keys require IEEE-754 binary64 doubles");
    uint64_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    output.push_back('#');
    appendHex(output, bits, 16);
}

// Encode byte length before the value so adjacent fields cannot absorb separators.
inline void appendField(std::string& output, const std::string& value) {
    output.append(std::to_string(value.size())).push_back(':');
    output.append(value);
}

// Preserve std::quoted's default quote/backslash escaping, including embedded NULs.
inline void appendQuoted(std::string& output, const std::string& value) {
    output.push_back('"');
    for (char byte : value) {
        if (byte == '"' || byte == '\\') output.push_back('\\');
        output.push_back(byte);
    }
    output.push_back('"');
}

} // namespace cachekey
} // namespace md
