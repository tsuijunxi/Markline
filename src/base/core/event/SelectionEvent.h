//
//  SelectionEvent.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "Event.h"
#include "EventTarget.h"
#include "SelectionResolver.h"

#include <string>
#include <utility>

namespace md {

enum class SelectionPhase {
    Start = 0,
    Change = 1,
    End = 2,
    Cancel = 3
};

class SelectionEvent final : public Event {
public:
    SelectionEvent(uint64_t sequence, uint64_t documentGeneration, EventOrigin origin, SelectionPhase phase, EventPoint anchorPoint, EventPoint focusPoint, SelectionSnapshot snapshot)
        : Event(EventType::Selection, sequence, documentGeneration), origin_(origin), phase_(phase), anchorPoint_(anchorPoint), focusPoint_(focusPoint), snapshot_(std::move(snapshot)) {}
    SelectionEvent(uint64_t sequence, uint64_t documentGeneration, EventOrigin origin, SelectionPhase phase, EventPoint anchorPoint, EventPoint focusPoint, SourceRange sourceRange, std::string selectedText)
        : Event(EventType::Selection, sequence, documentGeneration), origin_(origin), phase_(phase), anchorPoint_(anchorPoint), focusPoint_(focusPoint) {
        snapshot_.sourceRange = sourceRange;
        snapshot_.selectedText = std::move(selectedText);
    }

    EventOrigin origin() const { return origin_; }
    SelectionPhase phase() const { return phase_; }
    const EventPoint& anchorPoint() const { return anchorPoint_; }
    const EventPoint& focusPoint() const { return focusPoint_; }
    const SourceRange& sourceRange() const { return snapshot_.sourceRange; }
    const std::string& selectedText() const { return snapshot_.selectedText; }
    const SelectionSnapshot& snapshot() const { return snapshot_; }

private:
    EventOrigin origin_ = EventOrigin::Programmatic;
    SelectionPhase phase_ = SelectionPhase::Cancel;
    EventPoint anchorPoint_;
    EventPoint focusPoint_;
    SelectionSnapshot snapshot_;
};

} // namespace md
