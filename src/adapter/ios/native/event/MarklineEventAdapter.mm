//
//  MarklineEventAdapter.mm
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MarklineEventAdapter.h"

#include "ValueBridge.h"

@implementation MarklineEventAdapter

+ (NSString *)stringOrNil:(const std::string &)value {
    return value.empty() ? nil : md::ValueBridge::string(value);
}

+ (MarklineEventTargetRole)targetRoleFromCore:(md::HitRegionRole)role {
    switch (role) {
        case md::HitRegionRoleLink: return MarklineEventTargetRoleLink;
        case md::HitRegionRoleImage: return MarklineEventTargetRoleImage;
        case md::HitRegionRoleTask: return MarklineEventTargetRoleTask;
        case md::HitRegionRoleNone: return MarklineEventTargetRoleNone;
    }
    return MarklineEventTargetRoleNone;
}

+ (MarklineEventOrigin)originFromCore:(md::EventOrigin)origin {
    switch (origin) {
        case md::EventOrigin::Touch: return MarklineEventOriginTouch;
        case md::EventOrigin::Accessibility: return MarklineEventOriginAccessibility;
        case md::EventOrigin::Programmatic: return MarklineEventOriginProgrammatic;
    }
    return MarklineEventOriginProgrammatic;
}

+ (MarklineDefaultActionKind)actionKindFromCore:(md::DefaultActionKind)kind {
    switch (kind) {
        case md::DefaultActionKind::NavigateLink: return MarklineDefaultActionKindNavigateLink;
        case md::DefaultActionKind::OpenImage: return MarklineDefaultActionKindOpenImage;
        case md::DefaultActionKind::ToggleTask: return MarklineDefaultActionKindToggleTask;
        case md::DefaultActionKind::None: return MarklineDefaultActionKindNone;
    }
    return MarklineDefaultActionKindNone;
}

+ (MarklineDefaultActionStatus)actionStatusFromCore:(md::DefaultActionStatus)status {
    switch (status) {
        case md::DefaultActionStatus::Ready: return MarklineDefaultActionStatusReady;
        case md::DefaultActionStatus::Prevented: return MarklineDefaultActionStatusPrevented;
        case md::DefaultActionStatus::Handled: return MarklineDefaultActionStatusHandled;
        case md::DefaultActionStatus::Unsupported: return MarklineDefaultActionStatusUnsupported;
        case md::DefaultActionStatus::StaleGeneration: return MarklineDefaultActionStatusStaleGeneration;
        case md::DefaultActionStatus::InvalidTarget: return MarklineDefaultActionStatusInvalidTarget;
    }
    return MarklineDefaultActionStatusInvalidTarget;
}

+ (MarklineEventTarget *)targetFromCore:(const md::EventTarget &)target {
    const md::SourceRange range = target.sourceRange();
    const NSRange sourceRange = range.isValid() ? NSMakeRange((NSUInteger)range.start, (NSUInteger)(range.end - range.start)) : NSMakeRange(NSNotFound, 0);
    return [[MarklineEventTarget alloc] initWithIdentifier:target.identifier() parentIdentifier:target.parentIdentifier() role:[self targetRoleFromCore:target.role()] sourceRange:sourceRange URL:[self stringOrNil:target.url()] label:[self stringOrNil:target.label()] taskMark:[self stringOrNil:target.taskMark()]];
}

+ (MarklineActivateEvent *)activateEventFromCore:(const md::ActivateEvent &)event {
    return [[MarklineActivateEvent alloc] initWithSequence:event.sequence() documentGeneration:event.documentGeneration() origin:[self originFromCore:event.origin()] documentPoint:CGPointMake(event.documentPoint().x(), event.documentPoint().y()) target:[self targetFromCore:event.target()]];
}

+ (MarklineSelectionPhase)selectionPhaseFromCore:(md::SelectionPhase)phase {
    switch (phase) {
        case md::SelectionPhase::Start: return MarklineSelectionPhaseStart;
        case md::SelectionPhase::Change: return MarklineSelectionPhaseChange;
        case md::SelectionPhase::End: return MarklineSelectionPhaseEnd;
        case md::SelectionPhase::Cancel: return MarklineSelectionPhaseCancel;
    }
    return MarklineSelectionPhaseCancel;
}

+ (MarklineTextAffinity)textAffinityFromCore:(md::TextAffinity)affinity {
    return affinity == md::TextAffinity::Downstream ? MarklineTextAffinityDownstream : MarklineTextAffinityUpstream;
}

+ (NSRange)sourceRangeFromCore:(md::SourceRange)range {
    return range.isValid() ? NSMakeRange((NSUInteger)range.start, (NSUInteger)(range.end - range.start)) : NSMakeRange(NSNotFound, 0);
}

+ (MarklineSelectionRect *)selectionRectFromCoreRect:(const md::FrameRect &)rect sourceRange:(md::SourceRange)sourceRange blockContainerIdentifier:(const std::string &)blockContainerIdentifier baseline:(double)baseline lineIndex:(int)lineIndex {
    NSString *host = md::ValueBridge::string(blockContainerIdentifier) ?: @"";
    return [[MarklineSelectionRect alloc] initWithRect:CGRectMake(rect.x, rect.y, rect.width, rect.height) sourceRange:[self sourceRangeFromCore:sourceRange] blockContainerIdentifier:host baseline:baseline lineIndex:lineIndex];
}

+ (MarklineSelectionPosition *)selectionPositionFromCore:(const md::SelectionPosition &)position {
    MarklineSelectionRect *caret = [self selectionRectFromCoreRect:position.caretRect sourceRange:md::SourceRange{position.sourceOffset, position.sourceOffset} blockContainerIdentifier:position.blockContainerId baseline:0.0 lineIndex:-1];
    NSString *host = md::ValueBridge::string(position.blockContainerId) ?: @"";
    return [[MarklineSelectionPosition alloc] initWithSourceOffset:position.sourceOffset affinity:[self textAffinityFromCore:position.affinity] caretRect:caret blockContainerIdentifier:host rightToLeft:position.rightToLeft sourceRegionIdentifier:md::ValueBridge::string(position.sourceRegionIdentifier) sourceRegionOffset:position.sourceRegionOffset];
}

+ (MarklineSelectionSnapshot *)selectionSnapshotFromCore:(const md::SelectionSnapshot &)snapshot {
    NSMutableArray<MarklineSelectionRect *> *fragments = [NSMutableArray arrayWithCapacity:snapshot.fragments.size()];
    for (const md::SelectionFragment& fragment : snapshot.fragments) {
        [fragments addObject:[self selectionRectFromCoreRect:fragment.rect sourceRange:fragment.sourceRange blockContainerIdentifier:fragment.blockContainerId baseline:fragment.baseline lineIndex:fragment.lineIndex]];
    }
    return [[MarklineSelectionSnapshot alloc] initWithSourceRange:[self sourceRangeFromCore:snapshot.sourceRange] selectedText:md::ValueBridge::string(snapshot.selectedText) ?: @"" fragments:fragments startPosition:[self selectionPositionFromCore:snapshot.startPosition] endPosition:[self selectionPositionFromCore:snapshot.endPosition] backward:snapshot.backward];
}

+ (MarklineSelectionEvent *)selectionEventFromCore:(const md::SelectionEvent &)event {
    return [[MarklineSelectionEvent alloc] initWithSequence:event.sequence() documentGeneration:event.documentGeneration() origin:[self originFromCore:event.origin()] phase:[self selectionPhaseFromCore:event.phase()] anchorPoint:CGPointMake(event.anchorPoint().x(), event.anchorPoint().y()) focusPoint:CGPointMake(event.focusPoint().x(), event.focusPoint().y()) snapshot:[self selectionSnapshotFromCore:event.snapshot()]];
}

+ (MarklineDefaultActionDecision *)decisionFromCore:(const md::DefaultActionDecision &)decision target:(MarklineEventTarget *)target {
    return [[MarklineDefaultActionDecision alloc] initWithStatus:[self actionStatusFromCore:decision.status()] kind:[self actionKindFromCore:decision.action().kind()] target:target shouldExecute:decision.shouldExecute()];
}

+ (md::EventDisposition)coreDispositionFromPlatform:(MarklineEventDisposition)disposition {
    switch (disposition) {
        case MarklineEventDispositionContinue: return md::EventDisposition::Continue;
        case MarklineEventDispositionPreventDefault: return md::EventDisposition::PreventDefault;
        case MarklineEventDispositionHandled: return md::EventDisposition::Handled;
    }
    return md::EventDisposition::Continue;
}

@end
