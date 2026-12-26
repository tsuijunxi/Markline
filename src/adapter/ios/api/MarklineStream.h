//
//  MarklineStream.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@class MarklineDocument;
@class MarklineParam;

typedef NS_ENUM(NSInteger, MarklineStreamRenderStatus) {
    MarklineStreamRenderStatusPublished,
    MarklineStreamRenderStatusStale,
    MarklineStreamRenderStatusBuildFailed,
    MarklineStreamRenderStatusClosed,
    MarklineStreamRenderStatusInvalidRequest
};

/// Construction policy. All modes retain every input byte and complete every request callback.
typedef NS_ENUM(NSInteger, MarklineStreamSchedulingPolicy) {
    MarklineStreamSchedulingPolicyAdaptive,
    MarklineStreamSchedulingPolicyCoalesced,
    MarklineStreamSchedulingPolicyPlaybackBuffered
};

typedef NS_ENUM(NSInteger, MarklineStreamParseMode) {
    MarklineStreamParseModeFull,
    MarklineStreamParseModeIncremental,
    MarklineStreamParseModeReused,
    MarklineStreamParseModeFullFallback
};

/// A single revision's counters. NSTimeInterval fields use seconds, byte counts use UTF-8.
/// Detailed timings and buildMetrics are Debug-only; coarse scheduling durations remain available.
@interface MarklineStreamProfile : NSObject

/// Parsing strategy actually used for this revision.
@property (nonatomic, assign, readonly) MarklineStreamParseMode parseMode;

/// Total accumulated source length in UTF-8 bytes.
@property (nonatomic, assign, readonly) NSUInteger inputBytes;

/// Source bytes submitted by the selected parse path; excludes other scanning and cloning work.
@property (nonatomic, assign, readonly) NSUInteger parsedBytes;

/// Number of top-level blocks in the parsed snapshot.
@property (nonatomic, assign, readonly) NSUInteger blockCount;

/// Stable syntax blocks reused from the previous parse baseline.
@property (nonatomic, assign, readonly) NSUInteger reusedASTBlockCount;

/// Stable layout blocks cloned from the previous RenderNode baseline.
@property (nonatomic, assign, readonly) NSUInteger reusedRenderObjectBlockCount;

/// Whether this session allows RenderNode reuse; other cache layers remain independent.
@property (nonatomic, assign, readonly) BOOL renderObjectReuseEnabled;

/// Time spent checking stable layout blocks for reuse, in seconds.
@property (nonatomic, assign, readonly) NSTimeInterval reuseCheckDuration;

/// Time spent cloning reusable layout blocks, in seconds.
@property (nonatomic, assign, readonly) NSTimeInterval cloneDuration;

/// Time spent creating the new layout tree, in seconds.
@property (nonatomic, assign, readonly) NSTimeInterval renderObjectBuildDuration;

/// Combined measurement and placement time, in seconds.
@property (nonatomic, assign, readonly) NSTimeInterval measureLayoutDuration;

/// Time spent preparing layout environments, in seconds.
@property (nonatomic, assign, readonly) NSTimeInterval layoutSetupDuration;

/// Time spent measuring the layout tree, in seconds.
@property (nonatomic, assign, readonly) NSTimeInterval measureDuration;

/// Time spent placing the measured nodes, in seconds.
@property (nonatomic, assign, readonly) NSTimeInterval placementDuration;

/// Time spent assigning layout-node identities, in seconds.
@property (nonatomic, assign, readonly) NSTimeInterval nodeIdentityDuration;

/// Time spent projecting layout into render fragments, in seconds.
@property (nonatomic, assign, readonly) NSTimeInterval fragmentProjectionDuration;

/// Time spent building interaction indexes, in seconds.
@property (nonatomic, assign, readonly) NSTimeInterval interactionIndexDuration;

/// Time spent preparing the render document publication, in seconds.
@property (nonatomic, assign, readonly) NSTimeInterval publicationDuration;

/// Parse-stage duration including associated snapshot work, in seconds.
@property (nonatomic, assign, readonly) NSTimeInterval parseDuration;

/// Time spent inside the Markdown parser, in seconds.
@property (nonatomic, assign, readonly) NSTimeInterval parserDuration;

/// Time spent cloning syntax-tree data, in seconds.
@property (nonatomic, assign, readonly) NSTimeInterval astCloneDuration;

/// Time spent capturing parse snapshot metadata, in seconds.
@property (nonatomic, assign, readonly) NSTimeInterval snapshotDuration;

/// Layout/build stage duration used by streaming scheduling, in seconds.
@property (nonatomic, assign, readonly) NSTimeInterval layoutDuration;

/// Time spent preparing this streaming build, in seconds.
@property (nonatomic, assign, readonly) NSTimeInterval prepareDuration;

/// Time spent committing reuse baselines after publication, in seconds.
@property (nonatomic, assign, readonly) NSTimeInterval baselineCommitDuration;

/// Total build duration, including playback-index preparation; excludes playback ticks and drawing.
@property (nonatomic, assign, readonly) NSTimeInterval totalDuration;

/// Diagnostic reason for full-parse fallback; empty when no reason was recorded.
@property (nonatomic, copy, readonly) NSString *fallbackReason;

/// Detailed build counters. Keys ending in Nanoseconds are durations; Count keys are work units.
@property (nonatomic, copy, readonly) NSDictionary<NSString *, NSNumber *> *buildMetrics;

@end

@interface MarklineStreamUpdate : NSObject
@property (nonatomic, readonly) NSTimeInterval replayReadyAt;

/// Monotonically increasing stream revision; independent of the document's layout generation.
@property (nonatomic, assign, readonly) uint64_t revision;

/// Build/publication outcome; inspect this before using document.
@property (nonatomic, assign, readonly) MarklineStreamRenderStatus status;

/// Whether this update represents completion of the input, not completion of playback.
@property (nonatomic, assign, readonly, getter = isFinal) BOOL final;

/// Published document when available; nil for stale, rejected or failed results.
@property (nonatomic, strong, readonly, nullable) MarklineDocument *document;

/// Build counters and timings when supplied; nil when no profile accompanies the update.
@property (nonatomic, strong, readonly, nullable) MarklineStreamProfile *profile;

/// YES only for a published status with a document.
@property (nonatomic, assign, readonly, getter = isPublished) BOOL published;

@end

/// Delivered asynchronously on the main queue; inspect status before using document.
typedef void (^MarklineStreamCompletion)(MarklineStreamUpdate *update);

/// Serial background builds with coalescing; submissions from multiple threads are serialized.
@interface MarklineStream : NSObject

/// Monotonically increasing stream revision; independent of the document's layout generation.
@property (nonatomic, assign, readonly) uint64_t revision;

/// Snapshot of all accumulated source text, including content not yet displayed.
@property (nonatomic, copy, readonly) NSString *content;

/// YES after finish or cancellation closes input; no further append or replace is accepted.
@property (nonatomic, assign, readonly, getter=isClosed) BOOL closed;

/// Whether this session allows RenderNode reuse; other cache layers remain independent.
@property (nonatomic, assign, readonly) BOOL renderObjectReuseEnabled;

/// Whether this stream prepares playback indexes on its worker. Defaults to NO.
@property (nonatomic, assign, readonly) BOOL preparesPlayback;


- (instancetype)init NS_UNAVAILABLE;

/// Creates a PlaybackBuffered serial session with RenderNode reuse enabled.
/// Connect MarklinePlaybackView.buildDemandHandler to setBuildDemand for playback backpressure.
/// Without consumer feedback, construction remains enabled.
- (instancetype)initWithParam:(MarklineParam *)param;

/// Controls RenderNode reuse only; AST and paragraph-transaction caches remain enabled.
- (instancetype)initWithParam:(MarklineParam *)param renderObjectReuseEnabled:(BOOL)renderObjectReuseEnabled;

/// Coalesced selects the newest revision with an 80ms minimum start interval.
/// PlaybackBuffered follows setBuildDemand without that interval, so a refill deadline is not delayed.
/// First content, replace and finish bypass either restriction.
- (instancetype)initWithParam:(MarklineParam *)param renderObjectReuseEnabled:(BOOL)renderObjectReuseEnabled schedulingPolicy:(MarklineStreamSchedulingPolicy)policy;

/// Enable for MarklinePlaybackView; completes playback preparation before callbacks.
/// Ordinary streams can leave this off. Scheduling and input semantics are unchanged.
- (instancetype)initWithParam:(MarklineParam *)param renderObjectReuseEnabled:(BOOL)renderObjectReuseEnabled schedulingPolicy:(MarklineStreamSchedulingPolicy)policy preparesPlayback:(BOOL)preparesPlayback NS_DESIGNATED_INITIALIZER;

/// Optional consumer feedback. YES resumes pending work; input and finalization remain independent.
/// Cancel on owner teardown to complete callbacks retained while demand is blocked.
- (void)setBuildDemand:(BOOL)needed;

/// Appends text and returns the queued revision, or zero if the request is rejected.
- (uint64_t)appendChunk:(NSString *)chunk completion:(nullable MarklineStreamCompletion)completion;

/// Replaces the source and invalidates work for the previous content.
- (uint64_t)replaceContent:(NSString *)content completion:(nullable MarklineStreamCompletion)completion;

/// Queues the final revision and closes input; create a new stream to start again.
- (uint64_t)finishWithCompletion:(nullable MarklineStreamCompletion)completion;

/// Closes input and invalidates pending work; does not synchronously interrupt a running build.
- (void)cancel;

@end

NS_ASSUME_NONNULL_END
