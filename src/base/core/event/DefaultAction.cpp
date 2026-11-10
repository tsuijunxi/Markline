//
//  DefaultAction.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "DefaultAction.h"

namespace md {

DefaultActionKind DefaultAction::kindForRole(HitRegionRole role) {
    switch (role) {
        case HitRegionRoleLink: return DefaultActionKind::NavigateLink;
        case HitRegionRoleImage: return DefaultActionKind::OpenImage;
        case HitRegionRoleTask: return DefaultActionKind::ToggleTask;
        case HitRegionRoleNone: return DefaultActionKind::None;
    }
    return DefaultActionKind::None;
}

} // namespace md
