//
//  CodeTextLayout.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <cstddef>
#include <string>

namespace md {

class CodeTextLayout final {
public:
    static std::string expandTabs(const std::string& text, size_t initialDisplayColumn = 0, size_t tabSize = 4, size_t* finalDisplayColumn = nullptr);
};

}
