//
//  EventTarget.h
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

enum class EventOrigin {
    Touch = 0,
    Accessibility = 1,
    Programmatic = 2
};

class EventPoint final {
public:
    EventPoint() = default;
    EventPoint(double x, double y) : x_(x), y_(y) {}

    double x() const { return x_; }
    double y() const { return y_; }

private:
    double x_ = 0.0;
    double y_ = 0.0;
};

class EventTarget final {
public:
    EventTarget() = default;
    EventTarget(int identifier, int parentIdentifier, HitRegionRole role, SourceRange sourceRange, std::string url, std::string label, std::string taskMark)
        : identifier_(identifier), parentIdentifier_(parentIdentifier), role_(role), sourceRange_(sourceRange), url_(std::move(url)), label_(std::move(label)), taskMark_(std::move(taskMark)) {}

    int identifier() const { return identifier_; }
    int parentIdentifier() const { return parentIdentifier_; }
    HitRegionRole role() const { return role_; }
    const SourceRange& sourceRange() const { return sourceRange_; }
    const std::string& url() const { return url_; }
    const std::string& label() const { return label_; }
    const std::string& taskMark() const { return taskMark_; }
    bool valid() const { return identifier_ >= 0 && role_ != HitRegionRoleNone && sourceRange_.isValid(); }

private:
    int identifier_ = -1;
    int parentIdentifier_ = -1;
    HitRegionRole role_ = HitRegionRoleNone;
    SourceRange sourceRange_;
    std::string url_;
    std::string label_;
    std::string taskMark_;
};

} // namespace md
