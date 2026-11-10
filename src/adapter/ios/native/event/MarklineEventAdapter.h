//
//  MarklineEventAdapter.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MarklineView.h"

#include "ActivateEvent.h"
#include "DefaultAction.h"
#include "EventDisposition.h"
#include "SelectionEvent.h"

NS_ASSUME_NONNULL_BEGIN

@interface MarklineEventAdapter : NSObject

+ (MarklineActivateEvent *)activateEventFromCore:(const md::ActivateEvent &)event;
+ (MarklineSelectionEvent *)selectionEventFromCore:(const md::SelectionEvent &)event;
+ (MarklineSelectionSnapshot *)selectionSnapshotFromCore:(const md::SelectionSnapshot &)snapshot;
+ (MarklineDefaultActionDecision *)decisionFromCore:(const md::DefaultActionDecision &)decision target:(MarklineEventTarget *)target;
+ (md::EventDisposition)coreDispositionFromPlatform:(MarklineEventDisposition)disposition;

@end

NS_ASSUME_NONNULL_END
