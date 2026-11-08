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
