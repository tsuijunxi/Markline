//
//  SelectionController.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "SelectionController.h"

#include "RenderSnapshot.h"

#include <utility>

namespace md {

void SelectionController::clearLocked(uint64_t documentGeneration) {
    state_ = SelectionState::Inactive;
    documentGeneration_ = documentGeneration;
    anchorPoint_ = EventPoint();
    focusPoint_ = EventPoint();
    snapshot_ = SelectionSnapshot();
}

SelectionUpdate SelectionController::transition(const RenderSnapshot& layout, const std::string& documentText, uint64_t documentGeneration, SelectionPhase phase, EventPoint anchorPoint, EventPoint focusPoint, SelectionGranularity granularity) {
    return transition(SelectionResolver(layout, documentText), documentGeneration, phase, anchorPoint, focusPoint, granularity);
}

SelectionUpdate SelectionController::transition(const SelectionResolver& resolver, uint64_t documentGeneration, SelectionPhase phase, EventPoint anchorPoint, EventPoint focusPoint, SelectionGranularity granularity) {
    std::lock_guard<std::mutex> lock(mutex_);
    SelectionUpdate update;
    update.phase = phase;
    update.documentGeneration = documentGeneration;
    update.anchorPoint = anchorPoint;
    update.focusPoint = focusPoint;

    if (phase == SelectionPhase::Cancel) {
        update.snapshot = std::move(snapshot_);
        clearLocked(documentGeneration);
        return update;
    }

    const bool startsSelection = phase == SelectionPhase::Start;
    if (documentGeneration == 0 || (!startsSelection && (state_ == SelectionState::Inactive || documentGeneration_ != documentGeneration))) {
        update.stale = documentGeneration_ != 0 && documentGeneration_ != documentGeneration;
        clearLocked(documentGeneration);
        return update;
    }

    SelectionSnapshot resolved = resolver.resolve(anchorPoint, focusPoint, granularity, !startsSelection);
    if (!resolved.valid()) {
        clearLocked(documentGeneration);
        return update;
    }

    documentGeneration_ = documentGeneration;
    anchorPoint_ = anchorPoint;
    focusPoint_ = focusPoint;
    snapshot_ = resolved;
    state_ = phase == SelectionPhase::End ? SelectionState::Selected : SelectionState::Selecting;
    update.state = state_;
    update.snapshot = std::move(resolved);
    return update;
}

SelectionUpdate SelectionController::current(uint64_t documentGeneration) const {
    std::lock_guard<std::mutex> lock(mutex_);
    SelectionUpdate update;
    update.documentGeneration = documentGeneration;
    if (documentGeneration == 0 || documentGeneration_ != documentGeneration || state_ == SelectionState::Inactive) return update;
    update.state = state_;
    update.phase = state_ == SelectionState::Selected ? SelectionPhase::End : SelectionPhase::Change;
    update.anchorPoint = anchorPoint_;
    update.focusPoint = focusPoint_;
    update.snapshot = snapshot_;
    return update;
}

SelectionUpdate SelectionController::selectAll(const RenderSnapshot& layout, const std::string& documentText, uint64_t documentGeneration) {
    return selectAll(SelectionResolver(layout, documentText), documentGeneration);
}

SelectionUpdate SelectionController::selectAll(const SelectionResolver& resolver, uint64_t documentGeneration) {
    std::lock_guard<std::mutex> lock(mutex_);
    clearLocked(documentGeneration);
    if (documentGeneration == 0) return {};
    snapshot_ = resolver.selectAll();
    if (!snapshot_.valid()) return {};
    const auto& start = snapshot_.startPosition.caretRect;
    const auto& end = snapshot_.endPosition.caretRect;
    anchorPoint_ = {start.x + start.width * 0.5, start.y + start.height * 0.5};
    focusPoint_ = {end.x + end.width * 0.5, end.y + end.height * 0.5};
    state_ = SelectionState::Selected;
    SelectionUpdate update;
    update.state = state_;
    update.phase = SelectionPhase::End;
    update.documentGeneration = documentGeneration;
    update.anchorPoint = anchorPoint_;
    update.focusPoint = focusPoint_;
    update.snapshot = snapshot_;
    return update;
}

void SelectionController::invalidate(uint64_t documentGeneration) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (documentGeneration_ == documentGeneration) return;
    clearLocked(documentGeneration);
}

} // namespace md
