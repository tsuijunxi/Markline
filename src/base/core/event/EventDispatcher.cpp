//
//  EventDispatcher.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "EventDispatcher.h"

#include "RenderTree.h"

#include <utility>

namespace md {
std::shared_ptr<const ActivateEvent> EventDispatcher::createActivateEvent(const RenderTree& tree, uint64_t documentGeneration, EventPoint documentPoint, EventOrigin origin) const {
    const std::shared_ptr<const RenderSnapshot>& snapshot = tree.renderSnapshot();
    if (!snapshot || documentGeneration == 0) return {};
    EventTarget target;
    EventPath path;
    if (!snapshot->targetAt(documentPoint.x(), documentPoint.y(), target, path)) return {};
    const uint64_t sequence = nextSequence_.fetch_add(1, std::memory_order_relaxed);
    return std::make_shared<const ActivateEvent>(sequence, documentGeneration, origin, documentPoint, std::move(target), std::move(path));
}

std::shared_ptr<const ActivateEvent> EventDispatcher::createActivateEventForTarget(const RenderTree& tree, uint64_t documentGeneration, int targetIdentifier, EventOrigin origin) const {
    const std::shared_ptr<const RenderSnapshot>& snapshot = tree.renderSnapshot();
    if (!snapshot || documentGeneration == 0) return {};
    EventTarget target;
    EventPath path;
    if (!snapshot->targetForIdentifier(targetIdentifier, target, path)) return {};
    const uint64_t sequence = nextSequence_.fetch_add(1, std::memory_order_relaxed);
    return std::make_shared<const ActivateEvent>(sequence, documentGeneration, origin, EventPoint(), std::move(target), std::move(path));
}

std::shared_ptr<const SelectionEvent> EventDispatcher::createSelectionEvent(uint64_t documentGeneration, EventPoint anchorPoint, EventPoint focusPoint, SelectionSnapshot snapshot, SelectionPhase phase, EventOrigin origin) const {
    if (documentGeneration == 0 || !snapshot.valid()) return {};
    const uint64_t sequence = nextSequence_.fetch_add(1, std::memory_order_relaxed);
    return std::make_shared<const SelectionEvent>(sequence, documentGeneration, origin, phase, anchorPoint, focusPoint, std::move(snapshot));
}

DefaultActionDecision EventDispatcher::complete(const ActivateEvent& event, EventDisposition disposition, uint64_t currentDocumentGeneration) const {
    const DefaultAction action(DefaultAction::kindForRole(event.target().role()), event.documentGeneration(), event.sequence(), event.target());
    if (event.documentGeneration() == 0 || event.documentGeneration() != currentDocumentGeneration) {
        return DefaultActionDecision(DefaultActionStatus::StaleGeneration, action);
    }
    if (!event.target().valid()) return DefaultActionDecision(DefaultActionStatus::InvalidTarget, action);
    if (disposition == EventDisposition::PreventDefault) return DefaultActionDecision(DefaultActionStatus::Prevented, action);
    if (disposition == EventDisposition::Handled) return DefaultActionDecision(DefaultActionStatus::Handled, action);
    if (!action.valid()) return DefaultActionDecision(DefaultActionStatus::Unsupported, action);
    return DefaultActionDecision(DefaultActionStatus::Ready, action);
}

} // namespace md
