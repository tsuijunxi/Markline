//
//  MLLargeMessageProfileViewController.mm
//  Markline
//
//  Created by tsuijunxi on 12/15/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MLLargeMessageProfileViewController.h"
#import <Markline/Markline.h>
#import "MarklineStreamProfileInternal.h"
#include "Graphics2D_iOS.h"
#include "RenderDocument.h"
#import <QuartzCore/QuartzCore.h>
#import <CommonCrypto/CommonDigest.h>
#import <mach/mach.h>
#include <atomic>
#include <memory>

static uint64_t MLStreamFootprint(bool& valid) {
    task_vm_info_data_t info = {};
    mach_msg_type_number_t size = TASK_VM_INFO_COUNT;
    valid = task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&info, &size) == KERN_SUCCESS;
    return info.phys_footprint;
}
static NSDictionary *MLStreamMemory(void) {
    bool valid = false;
    uint64_t bytes = MLStreamFootprint(valid);
    return @{@"valid":@(valid), @"bytes":@(bytes)};
}
struct MLStreamFootprintSampler {
    std::atomic<uint64_t> peak{0}, reads{0}, failures{0};
};
static NSString *MLStreamDigest(NSString *source) {
    NSData *data = [source dataUsingEncoding:NSUTF8StringEncoding];
    unsigned char digest[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(data.bytes, (CC_LONG)data.length, digest);
    NSMutableString *text = [NSMutableString string];
    for (unsigned char b : digest) [text appendFormat:@"%02x", b];
    return text;
}
static double MLStreamArgument(NSString *flag, double fallback) {
    NSArray *args = NSProcessInfo.processInfo.arguments;
    NSUInteger index = [args indexOfObject:flag];
    return index != NSNotFound && index + 1 < args.count ? [args[index + 1] doubleValue] : fallback;
}

// Sample-only access to the already published document; no calibration parse.
@interface MarklineDocument (MLStreamPlaybackCost)
- (std::shared_ptr<md::RenderDocument>)document;
@end

// CADisplayLink must not retain the controller after navigating back.
@interface MLStreamProfileClock : NSObject
@property (nonatomic, copy) void (^tick)(void);
- (void)fire:(CADisplayLink *)link;
@end
@implementation MLStreamProfileClock
- (void)fire:(CADisplayLink *)link { self.tick(); }
@end

@interface MLLargeMessageProfileViewController () <UIScrollViewDelegate>
@property (nonatomic, strong) UILabel *stats;
@property (nonatomic, strong) UIScrollView *scroll;
@property (nonatomic, strong) MarklineView *body;
@property (nonatomic, strong) MarklinePlaybackView *playback;
@property (nonatomic) CFTimeInterval playbackCompleteTime;
@property (nonatomic) double playbackTotalUnits;
@property (nonatomic) uint64_t installedRevision;
@property (nonatomic, strong) MarklineStream *stream;
@property (nonatomic, strong) NSTimer *inputTimer;
@property (nonatomic, strong) CADisplayLink *clock;
@property (nonatomic, copy) NSString *source;
@property (nonatomic, copy) NSArray<NSString *> *chunks;
@property (nonatomic, strong) NSMutableArray<NSDictionary *> *events;
@property (nonatomic, strong) NSMutableDictionary<NSString *, NSNumber *> *totals;
@property (nonatomic, strong) NSMutableArray<NSDictionary *> *memorySamples;
@property (nonatomic, strong) NSDictionary *baseline;
@property (nonatomic, strong) NSDictionary *settledMemory;
@property (nonatomic, strong) NSDictionary *releasedMemory;
@property (nonatomic, copy) NSString *runID;
@property (nonatomic) NSUInteger cursor;
@property (nonatomic) NSUInteger runToken;
@property (nonatomic) NSUInteger runOrdinal;
@property (nonatomic) CGFloat buildWidth;
@property (nonatomic) BOOL wasBackgrounded;
@property (nonatomic) NSUInteger pendingCallbacks;
@property (nonatomic) NSUInteger peakMemory;
@property (nonatomic, strong) dispatch_source_t footprintTimer;
@property (nonatomic, strong) dispatch_queue_t footprintQueue;
@property (nonatomic) std::shared_ptr<MLStreamFootprintSampler> footprintState;
@property (nonatomic) uint64_t finalRevision;
@property (nonatomic) CFTimeInterval startTime;
@property (nonatomic) CFTimeInterval inputStartTime;
@property (nonatomic) CFTimeInterval lastInputTime;
@property (nonatomic) NSTimeInterval inputInterval;
@property (nonatomic) NSTimeInterval inputDuration;
@property (nonatomic) BOOL finishSubmitted;
@property (nonatomic) double calibratedVisibleUnits;
@property (nonatomic) double unitsAtStart;
@property (nonatomic) CFTimeInterval finalCallbackTime;
@property (nonatomic) CFTimeInterval lastPaintEnd;
@property (nonatomic) CFTimeInterval lastSampleTime;
@property (nonatomic) BOOL running;
@property (nonatomic) BOOL followBottom;
@end

@implementation MLLargeMessageProfileViewController
- (void)viewDidLoad {
    [super viewDidLoad];
    self.title = @"大消息流式统计";
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(enteredBackground) name:UIApplicationDidEnterBackgroundNotification object:nil];
    self.view.backgroundColor = UIColor.systemBackgroundColor;
    self.navigationItem.rightBarButtonItems = @[
        [[UIBarButtonItem alloc] initWithTitle:@"开始" style:UIBarButtonItemStylePlain target:self action:@selector(startRun)],
        [[UIBarButtonItem alloc] initWithTitle:@"释放" style:UIBarButtonItemStylePlain target:self action:@selector(releaseRun)]];
    self.stats = [UILabel new];
    self.stats.font = [UIFont monospacedSystemFontOfSize:11 weight:UIFontWeightRegular];
    self.stats.numberOfLines = 0;
    [self.view addSubview:self.stats];
    self.scroll = [UIScrollView new];
    self.scroll.delegate = self;
    self.scroll.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
    [self.view addSubview:self.scroll];
    NSURL *url = [NSBundle.mainBundle URLForResource:@"markline_large_message_profile" withExtension:@"md"];
    NSError *error = nil;
    self.source = url ? [NSString stringWithContentsOfURL:url encoding:NSUTF8StringEncoding error:&error] : nil;
    if (self.source.length) self.stats.text = @"准备就绪：点击右上角“开始”。输入约 36 秒，上屏播放约 38 秒。\n过程和完成后均保留正文，统计日志自动保存。";
    if (!self.source.length) self.stats.text = [NSString stringWithFormat:@"无法读取输入：%@", error ?: @"资源缺失"];
}
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    [self layoutProfilePanels];
}
- (void)layoutProfilePanels {
    UIEdgeInsets safe = self.view.safeAreaInsets;
    CGFloat width = MIN(360, self.view.bounds.size.width - 32);
    self.stats.frame = CGRectMake(16, safe.top + 4, width, 190);
    self.scroll.frame = CGRectMake(16, safe.top + 198, width, MIN(400, MAX(1, self.view.bounds.size.height - safe.top - safe.bottom - 198)));
    // Freeze the build width for this run. A rotation must not silently rebuild
    // through an uninstrumented view path; restart explicitly at the new width.
}
- (void)viewDidAppear:(BOOL)animated {
    [super viewDidAppear:animated];
    if (!self.runID && [NSProcessInfo.processInfo.arguments containsObject:@"--stream-profile-autostart"]) [self startRun];
}
- (void)viewWillDisappear:(BOOL)animated {
    [super viewWillDisappear:animated];
    if (self.running) { self.running = NO; [self record:@"cancel" revision:0 fields:@{}]; [self saveReport:@"cancelled"]; }
    [self.inputTimer invalidate]; self.inputTimer = nil;
    [self.clock invalidate]; self.clock = nil;
    [self stopMemorySampling];
    [self.stream cancel];
#if MARKLINE_STREAM_PROFILING_ENABLED
    md::diagnostics::setSamplePaintObserver(self.body, nil);
#endif
    ++self.runToken;
}
- (void)enteredBackground { if (self.running) self.wasBackgrounded = YES; }
- (void)record:(NSString *)kind revision:(uint64_t)revision fields:(NSDictionary *)fields {
    NSMutableDictionary *event = [fields mutableCopy];
    event[@"kind"] = kind; event[@"revision"] = @(revision);
    event[@"atMs"] = @((CACurrentMediaTime() - self.startTime) * 1000);
    [self.events addObject:event];
}
- (void)add:(NSString *)key value:(double)value { self.totals[key] = @([self.totals[key] doubleValue] + value); }
- (void)startRun {
    if (!self.source.length) return;
    // The navigation controller may call viewDidAppear before our first panel
    // layout. Never let an initial zero scroll width normalize to a 1pt document.
    [self.view layoutIfNeeded];
    [self layoutProfilePanels];
    CGFloat width = CGRectGetWidth(self.scroll.bounds);
    if (!isfinite(width) || width < 100) {
        self.stats.text = @"等待有效视口尺寸，请在页面显示后点击开始。";
        return;
    }
    self.buildWidth = MIN(360, width);
    [self stopMemorySampling];
    [self.inputTimer invalidate]; [self.clock invalidate]; [self.stream cancel];
#if MARKLINE_STREAM_PROFILING_ENABLED
    md::diagnostics::setSamplePaintObserver(self.body, nil);
#endif
    self.playback.playbackChangeHandler = nil; self.playback.playbackCompletionHandler = nil;
    [self.playback releaseContent]; [self.playback removeFromSuperview]; self.playback = nil; self.body = nil; self.stream = nil;
    ++self.runToken;
    ++self.runOrdinal; self.wasBackgrounded = NO;
    self.events = [NSMutableArray array]; self.totals = [NSMutableDictionary dictionary];
    self.memorySamples = [NSMutableArray array];
    self.settledMemory = nil; self.releasedMemory = nil;
    self.cursor = 0; self.pendingCallbacks = 0; self.finalRevision = 0;
    self.playbackCompleteTime = 0; self.playbackTotalUnits = 0; self.installedRevision = 0;
    self.unitsAtStart = self.calibratedVisibleUnits;
    self.inputStartTime = 0; self.lastInputTime = 0; self.finishSubmitted = NO; self.finalCallbackTime = 0; self.lastPaintEnd = 0; self.lastSampleTime = 0;
    self.followBottom = YES; self.runID = NSUUID.UUID.UUIDString;
    NSMutableArray *chunks = [NSMutableArray array];
    NSUInteger chunkSize = (NSUInteger)MIN(4096, MAX(1, MLStreamArgument(@"--stream-profile-chunk", 64)));
    __block NSMutableString *chunk = [NSMutableString string];
    [self.source enumerateSubstringsInRange:NSMakeRange(0, self.source.length) options:NSStringEnumerationByComposedCharacterSequences usingBlock:^(NSString *substring, NSRange range, NSRange enclosing, BOOL *stop) {
        [chunk appendString:substring];
        if (chunk.length >= chunkSize) { [chunks addObject:[chunk copy]]; [chunk setString:@""]; }
    }];
    if (chunk.length) [chunks addObject:[chunk copy]];
    self.chunks = chunks;
    double targetSeconds = MAX(1, MLStreamArgument(@"--stream-profile-playback-seconds", 38));
    self.inputDuration = chunks.count > 1 ? MAX(0, MLStreamArgument(@"--stream-profile-input-seconds", targetSeconds * 0.95)) : 0;
    self.inputInterval = chunks.count > 1 ? self.inputDuration / (chunks.count - 1) : 0;
    // Retain the explicit interval override for existing targeted experiments.
    if ([NSProcessInfo.processInfo.arguments containsObject:@"--stream-profile-interval-ms"]) {
        self.inputInterval = MAX(0.001, MLStreamArgument(@"--stream-profile-interval-ms", 60) / 1000);
        self.inputDuration = self.inputInterval * MAX(0, (NSInteger)chunks.count - 1);
    }
    self.scroll.contentSize = CGSizeZero; self.scroll.contentOffset = CGPointZero;
    // Input loading/chunk construction precedes this baseline; session creation,
    // parsing, layout, publication and real onscreen drawing follow it.
    self.baseline = MLStreamMemory(); self.peakMemory = [self.baseline[@"bytes"] unsignedIntegerValue];
    self.startTime = CACurrentMediaTime(); self.running = YES;
    [self startMemorySampling];
    MarklineParam *param = [MarklineParam new];
    param.content = @""; param.maxWidth = self.buildWidth; param.fontSize = 14;
    // Fixed colors keep per-run comparisons independent of the device theme.
    param.foregroundColor = UIColor.blackColor; param.backgroundColor = UIColor.whiteColor;
    self.stream = [[MarklineStream alloc] initWithParam:param renderObjectReuseEnabled:YES schedulingPolicy:(MarklineStreamSchedulingPolicy)(NSInteger)MIN(2, MAX(0, MLStreamArgument(@"--stream-profile-scheduling", 2))) preparesPlayback:YES];
    __weak __typeof__(self) weakSelf = self;
#if MARKLINE_STREAM_PROFILING_ENABLED
    NSUInteger token = self.runToken;
    [self.stream ml_setBuildObserver:^(uint64_t revision, NSDictionary<NSString *,NSNumber *> *work) {
        // Include every worker execution, even if its completion is later stale.
        dispatch_async(dispatch_get_main_queue(), ^{
            __typeof__(self) self = weakSelf;
            if (!self || token != self.runToken || !self.running) return;
            for (NSString *key in work) [self add:key value:work[key].doubleValue];
            [self record:@"worker" revision:revision fields:work];
        });
    }];
#endif
    MLStreamProfileClock *target = [MLStreamProfileClock new];
    target.tick = ^{ [weakSelf sampleAndSettle]; };
    self.clock = [CADisplayLink displayLinkWithTarget:target selector:@selector(fire:)];
    [self.clock addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
    self.inputTimer = [NSTimer timerWithTimeInterval:0.001 repeats:NO block:^(NSTimer *timer) { [weakSelf sendNext]; }];
    [NSRunLoop.mainRunLoop addTimer:self.inputTimer forMode:NSRunLoopCommonModes];
    self.navigationItem.rightBarButtonItems.firstObject.title = @"重跑";
    NSLog(@"[MarklineLargeMessage] begin run=%@ buildWidth=%.2f chunks=%lu inputSpanMs=%.2f intervalMs=%.2f", self.runID, self.buildWidth, (unsigned long)self.chunks.count, self.inputDuration * 1000, self.inputInterval * 1000);
    [self record:@"begin" revision:0 fields:@{@"buildWidth":@(self.buildWidth), @"plannedInputSpanMs":@(self.inputDuration * 1000), @"intervalMs":@(self.inputInterval * 1000)}];
    [self refreshStats];
}
- (void)sendNext {
    if (!self.running || self.finishSubmitted) return;
    [self.inputTimer invalidate]; self.inputTimer = nil;
    if (!self.inputStartTime) self.inputStartTime = CACurrentMediaTime();
    MarklineStream *stream = self.stream;
    NSUInteger token = self.runToken;
    __weak __typeof__(self) weakSelf = self;
    MarklineStreamCompletion completion = ^(MarklineStreamUpdate *update) {
        __typeof__(self) self = weakSelf;
        if (!self || token != self.runToken || !self.running) return;
        [self consume:update];
    };
    uint64_t revision;
    if (self.cursor < self.chunks.count) {
        const double planned = self.cursor * self.inputInterval;
        const double lateness = MAX(0, CACurrentMediaTime() - self.inputStartTime - planned) * 1000;
        self.totals[@"maxInputLatenessMs"] = @(MAX([self.totals[@"maxInputLatenessMs"] doubleValue], lateness));
        NSString *chunk = self.chunks[self.cursor++];
        self.lastInputTime = CACurrentMediaTime();
        [self add:@"inputCallbacks" value:1];
        revision = [stream appendChunk:chunk completion:completion];
        [self record:@"input" revision:revision fields:@{@"utf16Units":@(chunk.length), @"index":@(self.cursor - 1), @"scheduledInputMs":@(planned * 1000), @"latenessMs":@(lateness)}];
    } else {
        self.finishSubmitted = YES;
        revision = [stream finishWithCompletion:completion];
        self.finalRevision = revision;
        [self add:@"finishRequests" value:1];
        [self record:@"finish" revision:revision fields:@{}];
    }
    [self add:@"submittedRequests" value:1];
    ++self.pendingCallbacks; // Rejected requests also deliver an async completion.
    if (!revision) [self add:@"rejectedRequests" value:1];
    if (!self.finishSubmitted) {
        if (self.cursor == self.chunks.count) [self sendNext];
        else {
            NSTimeInterval delay = MAX(0.001, self.inputStartTime + self.cursor * self.inputInterval - CACurrentMediaTime());
            self.inputTimer = [NSTimer timerWithTimeInterval:delay repeats:NO block:^(NSTimer *timer) { [weakSelf sendNext]; }];
            [NSRunLoop.mainRunLoop addTimer:self.inputTimer forMode:NSRunLoopCommonModes];
        }
    }
}
- (void)consume:(MarklineStreamUpdate *)update {
    if (self.pendingCallbacks) --self.pendingCallbacks;
    [self add:@"updateCallbacks" value:1];
    [self add:[NSString stringWithFormat:@"status_%ld", (long)update.status] value:1];
    [self record:@"update" revision:update.revision fields:@{@"status":@(update.status), @"final":@(update.isFinal), @"documentWidth":@(update.document.width), @"documentHeight":@(update.document.height)}];
    if (update.isPublished) {
        CFTimeInterval begin = CACurrentMediaTime();
        BOOL adopted = NO;
        if (!self.playback) {
            self.playback = [[MarklinePlaybackView alloc] initWithFrame:CGRectMake(0, 0, self.buildWidth, 1)];
            self.playback.playbackEnabled = YES;
            self.playback.playbackRate = MAX(1, (self.unitsAtStart > 0 ? self.unitsAtStart : self.source.length) / MAX(1, MLStreamArgument(@"--stream-profile-playback-seconds", 38)));
#if MARKLINE_STREAM_PROFILING_ENABLED
            const double fixedLead = MLStreamArgument(@"--stream-profile-fixed-lead-seconds", -1);
            if (fixedLead >= 0) [self.playback setValue:@(fixedLead) forKey:@"ml_refillLeadSecondsOverride"];
#endif
            __weak __typeof__(self) weakSelf = self;
#if MARKLINE_STREAM_PROFILING_ENABLED
            [self.playback ml_setLifecycleObserver:^(MLPlaybackDiagnosticEvent event, uint64_t revision) {
                __typeof__(self) self = weakSelf;
                if (!self.running) return;
                NSString *kind;
                switch (event) {
                    case MLPlaybackDiagnosticInstalled: self.installedRevision = revision; kind = @"installed"; [self add:@"installedDocuments" value:1]; break;
                    case MLPlaybackDiagnosticBuffered: kind = @"buffered"; [self add:@"bufferedDocuments" value:1]; break;
                    case MLPlaybackDiagnosticDiscarded: kind = @"discardedPending"; [self add:@"discardedPendingDocuments" value:1]; break;
                    case MLPlaybackDiagnosticBufferEmpty: kind = @"bufferEmpty"; [self add:@"bufferEmptyEvents" value:1]; break;
                    case MLPlaybackDiagnosticBufferResumed: kind = @"bufferResumed"; [self add:@"bufferResumedEvents" value:1]; break;
                    case MLPlaybackDiagnosticFirstUnitRevealed: kind = @"firstUnitRevealed"; break;
                    case MLPlaybackDiagnosticFinalUnitRevealed: kind = @"finalUnitRevealed"; break;
                    case MLPlaybackDiagnosticPresentationCompleted: kind = @"presentationCompleted"; break;
                }
                [self record:kind revision:revision fields:@{}];
            }];
#endif
            self.playback.playbackChangeHandler = ^(BOOL playing, CGFloat height) { [weakSelf layoutPlayback]; };
            self.playback.playbackCompletionHandler = ^{
                __typeof__(self) self = weakSelf;
                if (!self.running) return;
                self.playbackCompleteTime = CACurrentMediaTime();
                [self record:@"playbackComplete" revision:self.finalRevision fields:@{}];
                [self layoutPlayback];
            };
            if (MLStreamArgument(@"--stream-profile-scheduling", 2) == 2) {
                __weak MarklineStream *weakStream = self.stream;
                self.playback.buildDemandHandler = ^(BOOL needed) {
                    [weakStream setBuildDemand:needed];
                    [weakSelf add:needed ? @"buildDemandOn" : @"buildDemandOff" value:1];
                };
            }
            [self.scroll addSubview:self.playback];
        }
        if (update.isFinal) {
            const auto core = update.document.document;
            self.playbackTotalUnits = core ? core->playbackFrame(0, -1, false).total : 0;
            if (self.calibratedVisibleUnits <= 0 && core) {
                const auto calibrationStart = CACurrentMediaTime();
                double remaining = 0;
                core->advancePlaybackProgress(0, self.playbackTotalUnits, {}, &remaining);
                self.calibratedVisibleUnits = self.playbackTotalUnits - remaining;
                [self add:@"calibrationMs" value:(CACurrentMediaTime() - calibrationStart) * 1000];
            }
            self.playback.playbackRate = MAX(1, (self.unitsAtStart > 0 ? self.unitsAtStart : self.calibratedVisibleUnits) / MAX(1, MLStreamArgument(@"--stream-profile-playback-seconds", 38)));
        }
        adopted = [self.playback applyStreamUpdate:update replacingContent:NO];
        if (!self.body && self.playback.contentView) {
            self.body = self.playback.contentView;
            __weak __typeof__(self) weakSelf = self;
#if MARKLINE_STREAM_PROFILING_ENABLED
            md::diagnostics::setSamplePaintObserver(self.body, ^(bool mainHost, double milliseconds) {
                __typeof__(self) self = weakSelf;
                if (!self.running) return;
                [self add:@"renderCount" value:1]; [self add:@"renderMs" value:milliseconds];
                [self add:mainHost ? @"mainPaintCount" : @"blockPaintCount" value:1];
                self.lastPaintEnd = CACurrentMediaTime();
                [self record:@"planPaint" revision:self.installedRevision fields:@{@"mainHost":@(mainHost), @"cpuMs":@(milliseconds)}];
            });
#endif
        }
        if (adopted) { [self layoutPlayback]; [self add:@"adoptedUpdates" value:1]; }
        else [self add:@"adoptionFailures" value:1];
        [self add:@"mountMs" value:(CACurrentMediaTime() - begin) * 1000];
    }
    if (update.isFinal || update.revision == self.finalRevision) {
        self.finalCallbackTime = CACurrentMediaTime();
        self.totals[@"inputMatches"] = @([self.stream.content isEqualToString:self.source]);
        if (!update.isPublished) self.totals[@"finalFailed"] = @1;
    }
}
// Read process footprint off-main so a long layout/draw cannot hide its peak.
// The sampler retains only atomics, never the controller or a document.
- (void)layoutPlayback {
    if (!self.playback) return;
    self.playback.frame = CGRectMake(0, 0, self.buildWidth, MAX(1, self.playback.displayHeight));
    [self.playback layoutIfNeeded];
    self.scroll.contentSize = self.playback.bounds.size;
    if (self.followBottom && !self.scroll.dragging && !self.scroll.decelerating)
        [self.scroll setContentOffset:CGPointMake(0, MAX(0, self.scroll.contentSize.height - self.scroll.bounds.size.height)) animated:NO];
}
- (void)startMemorySampling {
    self.footprintState = std::make_shared<MLStreamFootprintSampler>();
    self.footprintState->peak.store(self.peakMemory, std::memory_order_relaxed);
    const auto state = self.footprintState;
    self.footprintQueue = dispatch_queue_create("com.markline.sample.footprint", DISPATCH_QUEUE_SERIAL);
    self.footprintTimer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, self.footprintQueue);
    dispatch_source_set_timer(self.footprintTimer, DISPATCH_TIME_NOW, 10 * NSEC_PER_MSEC, NSEC_PER_MSEC);
    dispatch_source_set_event_handler(self.footprintTimer, ^{
        bool valid = false;
        const uint64_t bytes = MLStreamFootprint(valid);
        state->reads.fetch_add(1, std::memory_order_relaxed);
        if (!valid) { state->failures.fetch_add(1, std::memory_order_relaxed); return; }
        // This queue is the sole writer; the main thread only reads the peak.
        if (bytes > state->peak.load(std::memory_order_relaxed)) state->peak.store(bytes, std::memory_order_relaxed);
    });
    dispatch_resume(self.footprintTimer);
}
- (void)stopMemorySampling {
    if (self.footprintTimer) {
        dispatch_source_cancel(self.footprintTimer);
        // Drain a possible in-flight read before freezing the final peak.
        dispatch_sync(self.footprintQueue, ^{});
        self.footprintTimer = nil; self.footprintQueue = nil;
    }
    if (self.footprintState) self.peakMemory = MAX(self.peakMemory, self.footprintState->peak.load(std::memory_order_relaxed));
}
- (void)sampleAndSettle {
    if (!self.running) return;
    CFTimeInterval now = CACurrentMediaTime();
    if (now - self.lastSampleTime >= 0.25) {
        self.lastSampleTime = now;
        if (self.footprintState) self.peakMemory = MAX(self.peakMemory, self.footprintState->peak.load(std::memory_order_relaxed));
        NSDictionary *memory = MLStreamMemory();
        if ([memory[@"valid"] boolValue]) self.peakMemory = MAX(self.peakMemory, [memory[@"bytes"] unsignedIntegerValue]);
        [self.memorySamples addObject:@{@"atMs":@((now - self.startTime) * 1000), @"sample":memory}];
        [self refreshStats];
    }
    BOOL finished = self.finalCallbackTime && !self.pendingCallbacks && (self.playbackCompleteTime || self.totals[@"finalFailed"]);
    BOOL quiet = now - MAX(self.playbackCompleteTime, self.lastPaintEnd) >= 0.5;
    // Missing final paint is reported as unavailable, never as a zero-duration draw.
    if (finished && quiet && (self.playbackCompleteTime || self.totals[@"finalFailed"])) {
        [self stopMemorySampling];
        self.settledMemory = MLStreamMemory();
        self.peakMemory = MAX(self.peakMemory, [self.settledMemory[@"bytes"] unsignedIntegerValue]);
        self.running = NO; [self.clock invalidate]; self.clock = nil;
        [self saveReport:self.totals[@"finalFailed"] ? @"failed" : @"complete"];
        [self refreshStats];
        if ([NSProcessInfo.processInfo.arguments containsObject:@"--stream-profile-auto-release"]) [self releaseRun];
    }
}
- (NSString *)work:(NSString *)stage {
    NSNumber *count = self.totals[[stage stringByAppendingString:@"Count"]];
    NSNumber *ms = self.totals[[stage stringByAppendingString:@"Ms"]];
    return count && ms ? [NSString stringWithFormat:@"%.0f 次 / %.2f ms", count.doubleValue, ms.doubleValue] : @"未采集";
}
- (void)refreshStats {
    double base = [self.baseline[@"bytes"] doubleValue];
    NSDictionary *current = self.settledMemory ?: self.memorySamples.lastObject[@"sample"] ?: self.baseline;
    NSString *build = self.totals[@"buildCount"] ? [NSString stringWithFormat:@"%.0f 次 / %.2f ms", [self.totals[@"buildCount"] doubleValue], [self.totals[@"buildMs"] doubleValue]] : @"未采集";
    self.stats.text = [NSString stringWithFormat:
        @"%@ · chunk %lu/%lu\n输入回调 %.0f · 更新回调 %.0f · 采纳 %.0f\n解析 %@\n排版 %@\n发布尝试 %@\n可见 CPU 绘制 %@\n构建（解析+排版+发布等）%@ · 挂载 %.2f ms\n输入完成 %@ · 播放完成 %@\n进程内存 Δ %.2f MiB · 采样峰值 Δ %.2f MiB\n释放后 Δ %@ · GPU/实际上屏未测量",
        self.running ? @"运行中" : @"已结束", (unsigned long)self.cursor, (unsigned long)self.chunks.count,
        [self.totals[@"inputCallbacks"] doubleValue], [self.totals[@"updateCallbacks"] doubleValue], [self.totals[@"adoptedUpdates"] doubleValue],
        [self work:@"parse"], [self work:@"layout"], [self work:@"publish"], [self work:@"render"],
        build, [self.totals[@"mountMs"] doubleValue],
        self.finalCallbackTime ? [NSString stringWithFormat:@"%.2f s", self.finalCallbackTime - self.inputStartTime] : @"接收中",
        self.playbackCompleteTime ? [NSString stringWithFormat:@"%.2f s", self.playbackCompleteTime - self.inputStartTime] : @"播放中",
        ([current[@"bytes"] doubleValue] - base) / 1048576.0, (self.peakMemory - base) / 1048576.0,
        self.releasedMemory ? [NSString stringWithFormat:@"%.2f MiB", ([self.releasedMemory[@"bytes"] doubleValue] - base) / 1048576.0] : @"点击释放"];
}
- (void)saveReport:(NSString *)status {
    NSMutableDictionary *report = [@{@"schemaVersion":@4, @"runID":self.runID ?: @"", @"status":status,
        @"detailedStageMetricsAvailable":@(MARKLINE_STREAM_PROFILING_ENABLED),
        @"runOrdinal":@(self.runOrdinal), @"applicationActiveAtFinish":@(UIApplication.sharedApplication.applicationState == UIApplicationStateActive),
        @"interruptedByBackground":@(self.wasBackgrounded),
        @"targetEnvironment":
#if TARGET_OS_SIMULATOR
        @"simulator",
#else
        @"physical-device",
#endif
        @"buildConfiguration":NSBundle.mainBundle.infoDictionary[@"MLBuildConfiguration"] ?: @"unknown",
        @"schedulingPolicy":@(MLStreamArgument(@"--stream-profile-scheduling", 2)),
        @"measurementSchema":@"actual-md4c-and-playback-lifecycle-v1",
        @"sourceSHA256":MLStreamDigest(self.source ?: @""), @"utf8Bytes":@([self.source lengthOfBytesUsingEncoding:NSUTF8StringEncoding]),
        @"totals":self.totals ?: @{}, @"events":self.events ?: @[], @"memorySamples":self.memorySamples ?: @[],
        @"memoryBaseline":self.baseline ?: @{}, @"memorySettled":self.settledMemory ?: @{}, @"memoryReleased":self.releasedMemory ?: @{},
        @"peakSamplingIntervalMs":@10,
        @"peakSamplingThread":@"independent serial background queue",
        @"peakSampleReads":@(self.footprintState ? self.footprintState->reads.load(std::memory_order_relaxed) : 0),
        @"peakSampleFailures":@(self.footprintState ? self.footprintState->failures.load(std::memory_order_relaxed) : 0),
        @"peakDeltaBytes":@((int64_t)self.peakMemory - [self.baseline[@"bytes"] longLongValue]),
        @"sampledPeakBytes":@(self.peakMemory), @"inputChunks":@(self.chunks.count), @"pendingCallbacks":@(self.pendingCallbacks),
        @"buildWidth":@(self.buildWidth), @"documentWidth":@(self.body.bounds.size.width), @"documentHeight":@(self.body.bounds.size.height),
        @"width":@(self.scroll.bounds.size.width), @"viewportHeight":@(self.scroll.bounds.size.height), @"intervalMs":@(self.inputInterval * 1000),
        @"inputPacing":@"uniform-absolute-deadlines", @"plannedInputSpanMs":@(self.inputDuration * 1000),
        @"actualInputSpanMs":@((self.lastInputTime - self.inputStartTime) * 1000),
        @"osVersion":UIDevice.currentDevice.systemVersion,
        @"configuration":
#if DEBUG
        @"Debug",
#else
        @"Release",
#endif
        @"displayHeight":@(self.playback.displayHeight), @"reduceMotionEnabled":@(UIAccessibilityIsReduceMotionEnabled()),
        @"calibratedPlayback":@(self.unitsAtStart > 0), @"visiblePlaybackUnits":@(self.calibratedVisibleUnits),
        @"refillPolicy":MLStreamArgument(@"--stream-profile-fixed-lead-seconds", -1) >= 0 ? @"fixed-lead" : @"latency-deadline",
        @"presentationMode":@"weighted-playback", @"playbackTargetSeconds":@(MLStreamArgument(@"--stream-profile-playback-seconds",38)),
        @"playbackRate":@(self.playback.playbackRate), @"playbackTotalUnits":@(self.playbackTotalUnits),
        @"playbackCompleteWallMs":self.playbackCompleteTime ? @((self.playbackCompleteTime - self.inputStartTime) * 1000) : NSNull.null,
        @"finalCallbackWallMs":self.finalCallbackTime ? @((self.finalCallbackTime - self.inputStartTime) * 1000) : NSNull.null,
        @"finalCPUDrawWallMs":self.lastPaintEnd ? @((self.lastPaintEnd - self.inputStartTime) * 1000) : NSNull.null,
        @"actualPresentedMs":NSNull.null, @"gpuCompletionMs":NSNull.null,
        @"contracts":@{
            @"counts":@"Input callbacks submit chunks; update callbacks include stale/rejected/finish. Actual parse/layout/publication attempts are counted on the worker, including discarded work. Full-document layout count is not paragraph count. Paint event revision is the host-bound stream revision at observation, not a native layer generation.",
            @"stages":@"Parser invocation; layout includes measure, placement and fragment/index projection; publication includes render-plan preparation and commit. Build total also includes setup, tree creation and baseline commit. Render counts cover native RenderPlan paint passes in the host and its code/table descendants; hostDraw is separately measured and overlaps main paint. Per-stage durations are cumulative wall durations, not additive to end-to-end latency.",
            @"total":@"Input completion, last observed CPU plan paint, and playback completion are separate clocks. Playback also reveals masks through compositing without a new CPU paint for every character. Input uses absolute deadlines over 95% of the 38s playback target by default; lateness is recorded rather than hidden. Playback uses weighted units. GPU/presentation are not measured.",
            @"memory":@"TASK_VM_INFO.phys_footprint process-wide; baseline after fixture/chunk loading, before session creation. 10ms independent background sampling tracks the peak; 250ms main-thread samples form the sparse curve; either can miss shorter peaks; includes measurement buffers, platform caches and backing stores; not exclusive C++ bytes. Later runs reuse process caches; compare runOrdinal and baseline rather than treating reruns as cold starts.",
            @"logging":@"Events buffered in sample; JSON and one summary log after observation. No raw source logged. Full detail only Debug or uniformly opt-in MARKLINE_ENABLE_STREAM_PROFILING=1."}} mutableCopy];
    NSURL *dir = [NSFileManager.defaultManager URLsForDirectory:NSDocumentDirectory inDomains:NSUserDomainMask].firstObject;
    NSError *error = nil;
    NSData *data = [NSJSONSerialization dataWithJSONObject:report options:NSJSONWritingPrettyPrinted error:&error];
    BOOL saved = data && [data writeToURL:[dir URLByAppendingPathComponent:@"large-message-stream-profile.json"] options:NSDataWritingAtomic error:&error];
    NSURL *history = [dir URLByAppendingPathComponent:@"large-message-stream-profile" isDirectory:YES];
    [NSFileManager.defaultManager createDirectoryAtURL:history withIntermediateDirectories:YES attributes:nil error:nil];
    if (data) [data writeToURL:[history URLByAppendingPathComponent:[NSString stringWithFormat:@"run-%lu.json", (unsigned long)self.runOrdinal]] options:NSDataWritingAtomic error:nil];
    NSLog(@"[MarklineLargeMessage] status=%@ totals=%@ finalCPUDrawWallMs=%@ memoryDeltaMiB=%.2f peakDeltaMiB=%.2f saved=%d error=%@", status, self.totals, report[@"finalCPUDrawWallMs"], ([self.settledMemory[@"bytes"] doubleValue] - [self.baseline[@"bytes"] doubleValue]) / 1048576.0, (self.peakMemory - [self.baseline[@"bytes"] doubleValue]) / 1048576.0, saved, error);
}
- (void)releaseRun {
    if (!self.runID) return;
    [self stopMemorySampling];
    [self.inputTimer invalidate]; self.inputTimer = nil; [self.clock invalidate]; self.clock = nil;
    [self.stream cancel]; self.stream = nil;
#if MARKLINE_STREAM_PROFILING_ENABLED
    md::diagnostics::setSamplePaintObserver(self.body, nil);
#endif
    self.playback.playbackChangeHandler = nil; self.playback.playbackCompletionHandler = nil;
    [self.playback releaseContent]; [self.playback removeFromSuperview]; self.playback = nil; self.body = nil;
    self.scroll.contentSize = CGSizeZero;
    BOOL interrupted = self.running;
    self.running = NO;
    NSUInteger token = ++self.runToken;
    __weak __typeof__(self) weakSelf = self;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
        __typeof__(self) self = weakSelf;
        if (!self || self.runToken != token) return;
        self.releasedMemory = MLStreamMemory();
        [self saveReport:interrupted ? @"cancelled-and-released" : @"released"];
        [self refreshStats];
        if (!interrupted && self.runOrdinal < (NSUInteger)MIN(5, MAX(1, MLStreamArgument(@"--stream-profile-runs", 1)))) [self startRun];
    });
}
- (void)scrollViewWillBeginDragging:(UIScrollView *)scrollView { self.followBottom = NO; }
- (void)scrollViewDidEndDragging:(UIScrollView *)scrollView willDecelerate:(BOOL)decelerate {
    if (!decelerate) self.followBottom = scrollView.contentOffset.y >= MAX(0, scrollView.contentSize.height - scrollView.bounds.size.height) - 8;
}
- (void)scrollViewDidEndDecelerating:(UIScrollView *)scrollView {
    self.followBottom = scrollView.contentOffset.y >= MAX(0, scrollView.contentSize.height - scrollView.bounds.size.height) - 8;
}
@end
