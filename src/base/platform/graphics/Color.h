//
//  Color.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

namespace md {

class Color {
public:
    virtual ~Color() = default;
    // Unknown custom colors retain conservative identity comparison.
    virtual bool equals(const Color& other) const noexcept { return this == &other; }
};

} // namespace md
