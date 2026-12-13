//
//  InteractionSpec.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "InteractionTypes.h"

#include <string>
#include <utility>

namespace md {

class InteractionSpec final {
public:
    InteractionSpec() = default;
    InteractionSpec(HitRegionRole role, std::string url, SourceRange sourceRange = {}, std::string ownerId = {}, std::string taskMark = {})
        : role_(role), url_(std::move(url)), taskMark_(std::move(taskMark)), ownerId_(std::move(ownerId)), sourceRange_(sourceRange) {}

    // Preserve inactive payloads too: owner/source metadata may still be consumed.
    bool empty() const {
        return role_ == HitRegionRoleNone && url_.empty() && taskMark_.empty() && ownerId_.empty() &&
            sourceRange_.start == -1 && sourceRange_.end == -1;
    }
    bool active() const { return role_ != HitRegionRoleNone; }
    HitRegionRole role() const { return role_; }
    const std::string& url() const { return url_; }
    const std::string& taskMark() const { return taskMark_; }
    const std::string& ownerId() const { return ownerId_; }
    SourceRange sourceRange() const { return sourceRange_; }

private:
    HitRegionRole role_ = HitRegionRoleNone;
    std::string url_;
    std::string taskMark_;
    std::string ownerId_;
    SourceRange sourceRange_;
};

} // namespace md
