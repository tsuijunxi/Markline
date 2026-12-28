//
//  InteractionTypes.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <cstdint>

namespace md {

enum HitRegionRole : uint8_t {
    HitRegionRoleNone = 0,
    HitRegionRoleLink = 1,
    HitRegionRoleImage = 2,
    HitRegionRoleTask = 3
};

struct SourceRange {
    int start = -1;
    int end = -1;

    bool isValid() const { return start >= 0 && end >= start; }
};

} // namespace md
