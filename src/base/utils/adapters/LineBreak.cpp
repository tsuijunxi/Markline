//
//  LineBreak.cpp
//  Markline
//
//  Created by tsuijunxi on 09/21/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "LineBreak.h"
#include "../../thirdparty/libunibreak/graphemebreak.h"
#include "../../thirdparty/libunibreak/linebreak.h"
#include "../../thirdparty/libunibreak/unibreakbase.h"
#include "../../thirdparty/libunibreak/wordbreak.h"
#include <mutex>

namespace md { namespace adapters {

std::vector<TextBoundaryStrength> breakOpportunities(const std::string& text, TextBoundaryKind kind, const char* language) {
    std::vector<TextBoundaryStrength> result(text.size(), TextBoundaryStrength::None);
    if (text.empty()) return result;
    std::vector<char> raw(text.size());
    static std::once_flag lineInit, wordInit, graphemeInit;
    switch (kind) {
        case TextBoundaryKind::Line:
            std::call_once(lineInit, [] { init_linebreak(); });
            set_linebreaks_utf8(reinterpret_cast<const utf8_t*>(text.data()), text.size(), language, raw.data());
            for (size_t i = 0; i < raw.size(); ++i) {
                if (raw[i] == LINEBREAK_MUSTBREAK) result[i] = TextBoundaryStrength::Must;
                else if (raw[i] == LINEBREAK_ALLOWBREAK) result[i] = TextBoundaryStrength::Allow;
                else if (raw[i] == LINEBREAK_INSIDEACHAR) result[i] = TextBoundaryStrength::InsideCharacter;
                else if (raw[i] == LINEBREAK_INDETERMINATE) result[i] = TextBoundaryStrength::Indeterminate;
            }
            break;
        case TextBoundaryKind::Word:
            std::call_once(wordInit, [] { init_wordbreak(); });
            set_wordbreaks_utf8(reinterpret_cast<const utf8_t*>(text.data()), text.size(), language, raw.data());
            for (size_t i = 0; i < raw.size(); ++i) {
                if (raw[i] == WORDBREAK_BREAK) result[i] = TextBoundaryStrength::Allow;
                else if (raw[i] == WORDBREAK_INSIDEACHAR) result[i] = TextBoundaryStrength::InsideCharacter;
            }
            break;
        case TextBoundaryKind::Grapheme:
            std::call_once(graphemeInit, [] { init_graphemebreak(); });
            set_graphemebreaks_utf8(reinterpret_cast<const utf8_t*>(text.data()), text.size(), language, raw.data());
            for (size_t i = 0; i < raw.size(); ++i) {
                if (raw[i] == GRAPHEMEBREAK_BREAK) result[i] = TextBoundaryStrength::Allow;
                else if (raw[i] == GRAPHEMEBREAK_INSIDEACHAR) result[i] = TextBoundaryStrength::InsideCharacter;
            }
            break;
    }
    return result;
}

}}
