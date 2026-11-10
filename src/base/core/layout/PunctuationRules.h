//
//  PunctuationRules.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

//
//  PunctuationRules.h
//  Markline
//

#ifndef PunctuationRules_h
#define PunctuationRules_h

#include "InlineItem.h"

#include <cstdint>
#include <string>

namespace md {

enum class PunctuationRuleRole {
    None,
    AvoidLineStart,
    AvoidLineEnd,
    Hanging
};

struct HangingPunctuationAdjustment {
    bool applies = false;
    double amount = 0.0;
    PunctuationRuleRole role = PunctuationRuleRole::None;
};

class PunctuationRules final {
public:
    static bool isLineStartProhibited(int32_t codePoint);
    static bool isLineEndProhibited(int32_t codePoint);
    static bool isHanging(int32_t codePoint);
    static bool avoidsLineStart(const InlineItem& item);
    static bool avoidsLineEnd(const InlineItem& item);
    static HangingPunctuationAdjustment hangingAdjustment(const InlineItem& item, double measuredWidth);
};

}

#endif
