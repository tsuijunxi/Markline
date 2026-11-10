//
//  ActivateEvent.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "Event.h"
#include "EventPath.h"
#include "EventTarget.h"

#include <utility>

namespace md {

class ActivateEvent final : public Event {
public:
    ActivateEvent(uint64_t sequence, uint64_t documentGeneration, EventOrigin origin, EventPoint documentPoint, EventTarget target, EventPath path = EventPath())
        : Event(EventType::Activate, sequence, documentGeneration), origin_(origin), documentPoint_(documentPoint), target_(std::move(target)), path_(std::move(path)) {}

    EventOrigin origin() const { return origin_; }
    const EventPoint& documentPoint() const { return documentPoint_; }
    const EventTarget& target() const { return target_; }
    const EventPath& path() const { return path_; }

private:
    EventOrigin origin_ = EventOrigin::Programmatic;
    EventPoint documentPoint_;
    EventTarget target_;
    EventPath path_;
};

} // namespace md
