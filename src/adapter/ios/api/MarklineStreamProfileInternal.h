//
//  MarklineStreamProfileInternal.h
//  Markline
//
//  Created by tsuijunxi on 11/25/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once
#import "MarklineStream.h"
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
