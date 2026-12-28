//
//  BreakOpportunity.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef BreakOpportunity_h
#define BreakOpportunity_h

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace md {

enum class BreakStrength : uint8_t {
    None,
    Allow,
    Must,
    Avoid
};

enum class BreakSource : uint8_t {
    Manual,
    UnicodeLineBreak,
    UnicodeWordBreak,
    UnicodeGraphemeBreak,
    Hyphenation
};

struct BreakOpportunity {
    size_t offset = 0;
    BreakStrength strength = BreakStrength::None;
    BreakSource source = BreakSource::UnicodeLineBreak;
    int penalty = 0;
};

class LineBreakResolver final {
public:
    static bool isClusterSafeOffset(const std::string& text, size_t offset);
    static std::vector<BreakOpportunity> filterClusterUnsafe(const std::string& text, const std::vector<BreakOpportunity>& opportunities);
    static std::vector<BreakOpportunity> collect(const std::string& text, const char* language = nullptr);
    static std::vector<BreakOpportunity> collectClusterSafe(const std::string& text, const char* language = nullptr);
};

}

#endif
