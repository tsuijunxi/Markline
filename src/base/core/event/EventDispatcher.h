//
//  EventDispatcher.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "ActivateEvent.h"
#include "DefaultAction.h"
#include "EventDisposition.h"
#include "SelectionEvent.h"

#include <atomic>
#include <memory>

namespace md {

class RenderTree;

class EventDispatcher final {
public:
    std::shared_ptr<const ActivateEvent> createActivateEvent(const RenderTree& tree, uint64_t documentGeneration, EventPoint documentPoint, EventOrigin origin) const;
    std::shared_ptr<const ActivateEvent> createActivateEventForTarget(const RenderTree& tree, uint64_t documentGeneration, int targetIdentifier, EventOrigin origin) const;
    std::shared_ptr<const SelectionEvent> createSelectionEvent(uint64_t documentGeneration, EventPoint anchorPoint, EventPoint focusPoint, SelectionSnapshot snapshot, SelectionPhase phase, EventOrigin origin) const;
    DefaultActionDecision complete(const ActivateEvent& event, EventDisposition disposition, uint64_t currentDocumentGeneration) const;

private:
    mutable std::atomic<uint64_t> nextSequence_{1};
};

} // namespace md
