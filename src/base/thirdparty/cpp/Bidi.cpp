#include "Bidi.h"

#include "Unicode.h"

#include <algorithm>
#include <numeric>

#ifdef MARKLINE_HAS_FRIBIDI
#include "fribidi.h"
#endif

namespace md { namespace thirdparty {

bool resolveBidi(const std::string& text, BidiResult& result) {
    result = {};
#ifdef MARKLINE_HAS_FRIBIDI
    const auto decoded = decodeUtf8(text);
    if (decoded.empty()) return false;
    const auto length = static_cast<FriBidiStrIndex>(decoded.size());
    std::vector<FriBidiChar> chars(decoded.size());
    std::vector<FriBidiCharType> types(decoded.size());
    std::vector<FriBidiBracketType> brackets(decoded.size());
    std::vector<FriBidiLevel> levels(decoded.size());
    for (size_t i = 0; i < decoded.size(); ++i) chars[i] = static_cast<FriBidiChar>(decoded[i].value);

    fribidi_get_bidi_types(chars.data(), length, types.data());
    fribidi_get_bracket_types(chars.data(), length, types.data(), brackets.data());
    FriBidiParType base = FRIBIDI_PAR_ON;
    if (!fribidi_get_par_embedding_levels_ex(types.data(), brackets.data(), length, &base, levels.data())) return false;

    result.codePoints.reserve(decoded.size());
    result.bidiTypes.reserve(decoded.size());
    result.levels.assign(levels.begin(), levels.end());
    result.utf8Offsets.reserve(decoded.size() + 1);
    for (const auto& point : decoded) result.utf8Offsets.push_back(point.offset);
    result.utf8Offsets.push_back(text.size());
    std::vector<FriBidiStrIndex> visualToLogical(decoded.size());
    for (size_t i = 0; i < decoded.size(); ++i) {
        result.codePoints.push_back(decoded[i].value);
        result.bidiTypes.push_back(static_cast<uint32_t>(types[i]));
    }
    for (size_t i = 0; i < decoded.size(); ++i) visualToLogical[i] = static_cast<FriBidiStrIndex>(i);
    if (!fribidi_reorder_line(FRIBIDI_FLAGS_DEFAULT, types.data(), length, 0, base, levels.data(), nullptr,
                              visualToLogical.data())) return false;
    result.visualToLogical.reserve(visualToLogical.size());
    for (const auto index : visualToLogical) result.visualToLogical.push_back(static_cast<size_t>(index));
    result.rightToLeft = FRIBIDI_IS_RTL(base);
    return true;
#else
    (void)text;
    (void)result;
    return false;
#endif
}

bool reorderBidiLine(const std::string& text,
                     const BidiResult& paragraph,
                     size_t textStart,
                     size_t textEnd,
                     std::vector<size_t>& visualTextOffsets) {
    if (paragraph.utf8Offsets.empty() || paragraph.utf8Offsets.back() != text.size()) return false;
    return reorderBidiLine(paragraph, textStart, textEnd, visualTextOffsets);
}

bool reorderBidiLine(const BidiResult& paragraph, size_t textStart, size_t textEnd, std::vector<size_t>& visualTextOffsets) {
    visualTextOffsets.clear();
    const auto& offsets = paragraph.utf8Offsets;
    if (offsets.empty() || textStart >= textEnd || textEnd > offsets.back() || paragraph.levels.size() + 1 != offsets.size()) return false;
    const size_t codePointStart = std::lower_bound(offsets.begin(), offsets.end(), textStart) - offsets.begin();
    const size_t codePointEnd = std::lower_bound(offsets.begin(), offsets.end(), textEnd) - offsets.begin();
    if (codePointStart >= codePointEnd) return false;

#ifdef MARKLINE_HAS_FRIBIDI
    if (paragraph.bidiTypes.size() != paragraph.levels.size()) return false;
    std::vector<FriBidiCharType> types(codePointEnd - codePointStart);
    for (size_t i = 0; i < types.size(); ++i) {
        types[i] = static_cast<FriBidiCharType>(paragraph.bidiTypes[codePointStart + i]);
    }
    std::vector<FriBidiLevel> levels(paragraph.levels.begin() + codePointStart, paragraph.levels.begin() + codePointEnd);
    std::vector<FriBidiStrIndex> map(types.size());
    std::iota(map.begin(), map.end(), 0);
    const FriBidiParType base = paragraph.rightToLeft ? FRIBIDI_PAR_RTL : FRIBIDI_PAR_LTR;
    const auto length = static_cast<FriBidiStrIndex>(codePointEnd - codePointStart);
    if (!fribidi_reorder_line(FRIBIDI_FLAGS_DEFAULT,
                              types.data(),
                              length,
                              0,
                              base,
                              levels.data(),
                              nullptr,
                              map.data())) {
        return false;
    }
    visualTextOffsets.reserve(codePointEnd - codePointStart);
    for (size_t i = 0; i < map.size(); ++i) {
        const size_t logical = static_cast<size_t>(map[i]);
        if (logical >= map.size()) return false;
        visualTextOffsets.push_back(offsets[codePointStart + logical]);
    }
    return true;
#else
    std::vector<size_t> order(codePointEnd - codePointStart);
    std::iota(order.begin(), order.end(), codePointStart);
    uint8_t maximum = 0;
    uint8_t lowestOdd = 0xff;
    for (size_t i = codePointStart; i < codePointEnd; ++i) {
        maximum = std::max(maximum, paragraph.levels[i]);
        if ((paragraph.levels[i] & 1u) != 0u) {
            lowestOdd = std::min(lowestOdd, paragraph.levels[i]);
        }
    }
    if (lowestOdd != 0xff) {
        for (int level = maximum; level >= lowestOdd; --level) {
            size_t start = 0;
            while (start < order.size()) {
                while (start < order.size() && paragraph.levels[order[start]] < level) ++start;
                size_t end = start;
                while (end < order.size() && paragraph.levels[order[end]] >= level) ++end;
                if (end > start) std::reverse(order.begin() + start, order.begin() + end);
                start = end;
            }
        }
    }
    visualTextOffsets.reserve(order.size());
    for (const size_t logical : order) visualTextOffsets.push_back(offsets[logical]);
    return true;
#endif
}

}}
