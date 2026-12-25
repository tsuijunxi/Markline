//
//  MarklineStreamProfileInternal.h
//  Markline
//
//  Created by tsuijunxi on 11/25/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once
#import "MarklineStream.h"
#import "MarklinePlaybackView.h"
namespace md { struct StreamBuildProfile; }
// Private adapter conversion. Public profile shape is identical in Debug and Release.
FOUNDATION_EXPORT MarklineStreamProfile * _Nonnull MLMakeStreamProfile(const md::StreamBuildProfile& value);

#include "DiagnosticTrace.h"
#if MARKLINE_STREAM_PROFILING_ENABLED
/// Private sample hook. Configure before the first submission; invoked on the
/// serial worker even for completed work later discarded as stale. Never block it.
@interface MarklineStream (SampleProfiling)
- (void)ml_setBuildObserver:(void (^ _Nullable)(uint64_t revision, NSDictionary<NSString *, NSNumber *> *work))observer;
@end
#endif

#if MARKLINE_STREAM_PROFILING_ENABLED
// Private diagnostic events, independent of accepted-update counts.
// Reveal checkpoints are logical state changes, not GPU/screen presentation.
typedef NS_ENUM(NSUInteger, MLPlaybackDiagnosticEvent) {
    MLPlaybackDiagnosticInstalled,
    MLPlaybackDiagnosticBuffered,
    MLPlaybackDiagnosticDiscarded,
    MLPlaybackDiagnosticBufferEmpty,
    MLPlaybackDiagnosticBufferResumed,
    MLPlaybackDiagnosticFirstUnitRevealed,
    MLPlaybackDiagnosticFinalUnitRevealed,
    MLPlaybackDiagnosticPresentationCompleted
};
@interface MarklinePlaybackView (SampleProfiling)
- (void)ml_setLifecycleObserver:(void (^ _Nullable)(MLPlaybackDiagnosticEvent event, uint64_t revision))observer;
@end
#endif
