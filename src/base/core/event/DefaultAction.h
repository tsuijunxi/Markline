//
//  DefaultAction.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "EventTarget.h"

#include <cstdint>
#include <utility>

namespace md {

enum class DefaultActionKind {
    None = 0,
    NavigateLink = 1,
    OpenImage = 2,
    ToggleTask = 3
};

enum class DefaultActionStatus {
    Ready = 0,
    Prevented = 1,
    Handled = 2,
    Unsupported = 3,
    StaleGeneration = 4,
    InvalidTarget = 5
};

class DefaultAction final {
public:
    DefaultAction() = default;
    DefaultAction(DefaultActionKind kind, uint64_t documentGeneration, uint64_t eventSequence, EventTarget target)
        : kind_(kind), documentGeneration_(documentGeneration), eventSequence_(eventSequence), target_(std::move(target)) {}

    DefaultActionKind kind() const { return kind_; }
    uint64_t documentGeneration() const { return documentGeneration_; }
    uint64_t eventSequence() const { return eventSequence_; }
    const EventTarget& target() const { return target_; }
    bool valid() const { return kind_ != DefaultActionKind::None && target_.valid(); }
    static DefaultActionKind kindForRole(HitRegionRole role);

private:
    DefaultActionKind kind_ = DefaultActionKind::None;
    uint64_t documentGeneration_ = 0;
    uint64_t eventSequence_ = 0;
    EventTarget target_;
};

class DefaultActionDecision final {
public:
    DefaultActionDecision() = default;
    DefaultActionDecision(DefaultActionStatus status, DefaultAction action) : status_(status), action_(std::move(action)) {}

    DefaultActionStatus status() const { return status_; }
    const DefaultAction& action() const { return action_; }
    bool shouldExecute() const { return status_ == DefaultActionStatus::Ready && action_.valid(); }

private:
    DefaultActionStatus status_ = DefaultActionStatus::InvalidTarget;
    DefaultAction action_;
};

} // namespace md
