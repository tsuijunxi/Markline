//
//  BreakOpportunity.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

//
//  BreakOpportunity.h
//  Markline
//

#ifndef BreakOpportunity_h
#define BreakOpportunity_h

#include <cstddef>
#include <string>
#include <vector>

namespace md {

enum class BreakStrength {
    None,
    Allow,
    Must,
    Avoid
};

enum class BreakSource {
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

struct LineBreakingPolicyOptions {
    bool enforceClusterSafety = true;
    bool enableHyphenation = false;
    bool enableCjkProhibition = false;
    bool enableHangingPunctuation = false;
    bool codeSpanNoWrap = false;
    const char* language = nullptr;
};

struct LineBreakingPolicyResult {
    std::vector<BreakOpportunity> opportunities;
    bool appliedClusterSafety = false;
    bool appliedHyphenation = false;
    bool appliedCjkProhibition = false;
    bool appliedHangingPunctuation = false;
    bool appliedCodeSpanNoWrap = false;
};

class LineBreakResolver final {
public:
    static bool isClusterSafeOffset(const std::string& text, size_t offset);
    static std::vector<BreakOpportunity> filterClusterUnsafe(const std::string& text, const std::vector<BreakOpportunity>& opportunities);
    static std::vector<BreakOpportunity> collect(const std::string& text, const char* language = nullptr);
    static std::vector<BreakOpportunity> collectClusterSafe(const std::string& text, const char* language = nullptr);
    static std::vector<BreakOpportunity> collectGraphemeBoundaries(const std::string& text, const char* language = nullptr);
    static LineBreakingPolicyResult resolvePolicy(const std::string& text, const LineBreakingPolicyOptions& options = LineBreakingPolicyOptions(),
        const std::vector<size_t>& hyphenationOffsets = std::vector<size_t>());
};

}

#endif
