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

typedef NS_ENUM(NSInteger, MarklineStreamParseMode) {
    MarklineStreamParseModeFull,
    MarklineStreamParseModeIncremental,
    MarklineStreamParseModeReused,
    MarklineStreamParseModeFullFallback
};

/// A single revision's counters. NSTimeInterval fields use seconds, byte counts use UTF-8.
/// Detailed timings and buildMetrics are Debug-only; coarse scheduling durations remain available.
@interface MarklineStreamProfile : NSObject

@property (nonatomic, assign, readonly) MarklineStreamParseMode parseMode;
@property (nonatomic, assign, readonly) NSUInteger inputBytes;
@property (nonatomic, assign, readonly) NSUInteger parsedBytes;
@property (nonatomic, assign, readonly) NSUInteger blockCount;
@property (nonatomic, assign, readonly) NSUInteger reusedASTBlockCount;
@property (nonatomic, assign, readonly) NSUInteger reusedRenderObjectBlockCount;
@property (nonatomic, assign, readonly) BOOL renderObjectReuseEnabled;
@property (nonatomic, assign, readonly) NSTimeInterval reuseCheckDuration;
@property (nonatomic, assign, readonly) NSTimeInterval cloneDuration;
@property (nonatomic, assign, readonly) NSTimeInterval renderObjectBuildDuration;
@property (nonatomic, assign, readonly) NSTimeInterval measureLayoutDuration;
@property (nonatomic, assign, readonly) NSTimeInterval layoutSetupDuration;
@property (nonatomic, assign, readonly) NSTimeInterval measureDuration;
@property (nonatomic, assign, readonly) NSTimeInterval placementDuration;
@property (nonatomic, assign, readonly) NSTimeInterval nodeIdentityDuration;
@property (nonatomic, assign, readonly) NSTimeInterval fragmentProjectionDuration;
@property (nonatomic, assign, readonly) NSTimeInterval interactionIndexDuration;
@property (nonatomic, assign, readonly) NSTimeInterval publicationDuration;
@property (nonatomic, assign, readonly) NSTimeInterval parseDuration;
@property (nonatomic, assign, readonly) NSTimeInterval parserDuration;
@property (nonatomic, assign, readonly) NSTimeInterval astCloneDuration;
@property (nonatomic, assign, readonly) NSTimeInterval snapshotDuration;
@property (nonatomic, assign, readonly) NSTimeInterval layoutDuration;
@property (nonatomic, assign, readonly) NSTimeInterval prepareDuration;
@property (nonatomic, assign, readonly) NSTimeInterval baselineCommitDuration;
@property (nonatomic, assign, readonly) NSTimeInterval totalDuration;
@property (nonatomic, copy, readonly) NSString *fallbackReason;

/// Detailed build counters. Keys ending in Nanoseconds are durations; Count keys are work units.
@property (nonatomic, copy, readonly) NSDictionary<NSString *, NSNumber *> *buildMetrics;

@end

@interface MarklineStreamUpdate : NSObject

@property (nonatomic, assign, readonly) uint64_t revision;
@property (nonatomic, assign, readonly) MarklineStreamRenderStatus status;
@property (nonatomic, assign, readonly, getter = isFinal) BOOL final;
@property (nonatomic, strong, readonly, nullable) MarklineDocument *document;
@property (nonatomic, strong, readonly, nullable) MarklineStreamProfile *profile;
@property (nonatomic, assign, readonly, getter = isPublished) BOOL published;

@end

/// Delivered asynchronously on the main queue; inspect status before using document.
typedef void (^MarklineStreamCompletion)(MarklineStreamUpdate *update);

/// Serial background builds with coalescing; submissions from multiple threads are serialized.
@interface MarklineStream : NSObject

@property (nonatomic, assign, readonly) uint64_t revision;

@property (nonatomic, copy, readonly) NSString *content;

@property (nonatomic, assign, readonly, getter=isClosed) BOOL closed;

@property (nonatomic, assign, readonly) BOOL renderObjectReuseEnabled;


- (instancetype)initWithParam:(MarklineParam *)param;

/// Controls RenderNode reuse only; AST and paragraph-transaction caches remain enabled.
- (instancetype)initWithParam:(MarklineParam *)param renderObjectReuseEnabled:(BOOL)renderObjectReuseEnabled NS_DESIGNATED_INITIALIZER;

- (instancetype)init NS_UNAVAILABLE;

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
