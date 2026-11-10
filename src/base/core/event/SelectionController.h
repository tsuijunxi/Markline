//
//  SelectionController.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "SelectionEvent.h"
#include "SelectionResolver.h"

#include <cstdint>
#include <mutex>
#include <string>

namespace md {

class RenderSnapshot;

enum class SelectionState {
    Inactive,
    Selecting,
    Selected
};

struct SelectionUpdate {
    SelectionState state = SelectionState::Inactive;
    SelectionPhase phase = SelectionPhase::Cancel;
    uint64_t documentGeneration = 0;
    EventPoint anchorPoint;
    EventPoint focusPoint;
    SelectionSnapshot snapshot;
    bool stale = false;

    bool active() const { return state != SelectionState::Inactive && snapshot.valid(); }
};

class SelectionController final {
public:
    SelectionUpdate selectAll(const RenderSnapshot& layout, const std::string& documentText, uint64_t documentGeneration);
    SelectionUpdate selectAll(const SelectionResolver& resolver, uint64_t documentGeneration);
    SelectionUpdate transition(const RenderSnapshot& layout, const std::string& documentText, uint64_t documentGeneration, SelectionPhase phase, EventPoint anchorPoint, EventPoint focusPoint, SelectionGranularity granularity = SelectionGranularity::Word);
    SelectionUpdate transition(const SelectionResolver& resolver, uint64_t documentGeneration, SelectionPhase phase, EventPoint anchorPoint, EventPoint focusPoint, SelectionGranularity granularity = SelectionGranularity::Word);
    SelectionUpdate current(uint64_t documentGeneration) const;
    void invalidate(uint64_t documentGeneration);

private:
    void clearLocked(uint64_t documentGeneration);

    mutable std::mutex mutex_;
    SelectionState state_ = SelectionState::Inactive;
    uint64_t documentGeneration_ = 0;
    EventPoint anchorPoint_;
    EventPoint focusPoint_;
    SelectionSnapshot snapshot_;
};

} // namespace md
