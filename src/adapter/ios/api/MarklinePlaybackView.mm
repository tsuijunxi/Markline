//
//  MarklinePlaybackView.mm
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MarklinePlaybackView.h"
#import "MarklineStreamProfileInternal.h"
#import "MarklineView.h"
#import "MarklineParam.h"
#import "MarklineStream.h"
#import "MarklineEngineInternal.h"
#include "../../../base/core/stream/PlaybackBuildBudget.h"
#import <QuartzCore/QuartzCore.h>
#include "RenderDocument.h"
#include "../../../base/core/render/PlaybackTextFade.h"
#include <cmath>

static char MarklinePlaybackViewportContext;

@interface MarklineDocument ()
@property std::shared_ptr<md::RenderDocument> document;
@end

@interface MarklineView (PlaybackObservation)
- (BOOL)bindPlaybackDocument:(MarklineDocument *)document;
- (void)updateVisiblePaintRect;
- (void)applyPlaybackFrame:(const md::PlaybackFrame *)frame;
- (void)applyPlaybackTextFade:(const md::PlaybackTextFade&)fade;
- (double)advancePlaybackProgress:(double)progress budget:(double)budget;
- (double)advancePlaybackProgress:(double)progress budget:(double)budget remainingBudget:(double *)remaining;
@property (nonatomic, copy) void (^documentBoundHandler)(MarklineDocument *);
@property (nonatomic, copy) void (^playbackGeometryDidChangeHandler)(void);
- (CGRect)playbackOverlayRect:(CGRect)rect blockIdentifier:(NSString *)identifier;
@end

// CADisplayLink retains its target; the clock must not keep its view alive.
@interface MarklinePlaybackClock : NSObject
@property (nonatomic, copy) void (^tick)(CADisplayLink *);
- (void)displayLinkDidFire:(CADisplayLink *)link;
@end

@implementation MarklinePlaybackClock
- (void)displayLinkDidFire:(CADisplayLink *)link { self.tick(link); }
@end

@interface MarklinePlaybackView () { md::PlaybackTextFade _textFade; }
@property (nonatomic, strong, readwrite) MarklineView *contentView;
@property (nonatomic, strong) MarklineDocument *currentDocument;
@property (nonatomic, strong) MarklineStreamUpdate *pendingUpdate;
@property (nonatomic, strong) CADisplayLink *playbackDisplayLink;
@property (nonatomic, strong) CAShapeLayer *revealMask;
@property (nonatomic, strong) CAShapeLayer *loadingLayer;
@property (nonatomic) BOOL notifiedLoading;
@property (nonatomic) CGRect notifiedLoadingRect;
@property (nonatomic) md::PlaybackFrame playbackFrame;
@property (nonatomic) md::PlaybackBuildBudget buildBudget;
@property (nonatomic) NSTimeInterval lastTick;
@property (nonatomic) NSTimeInterval idleSince;
@property (nonatomic) NSTimeInterval idleAdvanceTime;
@property (nonatomic) uint64_t lastRevision;
#if MARKLINE_STREAM_PROFILING_ENABLED
@property (nonatomic) uint64_t installedRevision;
@property (nonatomic, strong) NSNumber *ml_refillLeadSecondsOverride;
@property (nonatomic) BOOL observedBufferEmpty;
@property (nonatomic) BOOL observedFirstUnit;
@property (nonatomic) BOOL observedFinalUnit;
@property (nonatomic, copy) void (^lifecycleObserver)(MLPlaybackDiagnosticEvent, uint64_t);
#endif
@property (nonatomic) BOOL lastBuildDemand;
@property (nonatomic) BOOL hasBuildDemand;
@property (nonatomic) BOOL sourceFinished;
@property (nonatomic) BOOL applicationActive;
@property (nonatomic) CGFloat documentWidth;
@property (nonatomic) CGFloat notifiedHeight;
@property (nonatomic) BOOL notifiedPlaying;
@property (nonatomic) BOOL notifiedFading;
@property (nonatomic) BOOL completionNotified;
@property (nonatomic) CGFloat paintedHeight;
@property (nonatomic) CGFloat minimumPlaybackHeight;
@property (nonatomic, strong) NSHashTable<UIScrollView *> *observedScrollViews;
@end

@implementation MarklinePlaybackView
#if MARKLINE_STREAM_PROFILING_ENABLED
- (void)ml_setLifecycleObserver:(void (^)(MLPlaybackDiagnosticEvent, uint64_t))observer {
    self.lifecycleObserver = observer;
}

- (void)observeEvent:(MLPlaybackDiagnosticEvent)event revision:(uint64_t)revision {
    if (self.lifecycleObserver) self.lifecycleObserver(event, revision);
}

- (void)observeBuffer {
    if (!self.lifecycleObserver) return;
    BOOL empty = self.playbackEnabled && !self.playbackPaused && self.window && self.applicationActive && [self isInViewport] && self.currentDocument && !self.sourceFinished && !self.isPlaying && !self.pendingUpdate;
    if (empty == self.observedBufferEmpty) return;
    self.observedBufferEmpty = empty;
    [self observeEvent:empty ? MLPlaybackDiagnosticBufferEmpty : MLPlaybackDiagnosticBufferResumed revision:self.installedRevision];
}

#endif

- (instancetype)initWithFrame:(CGRect)frame {
    if ((self = [super initWithFrame:frame])) {
        _playbackRate = 60;
        _textFadeDuration = 0.3;
        _notifiedHeight = NAN;
        _applicationActive = UIApplication.sharedApplication.applicationState == UIApplicationStateActive;
        self.clipsToBounds = YES;
        [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(applicationStateChanged:) name:UIApplicationDidBecomeActiveNotification object:nil];
        [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(applicationStateChanged:) name:UIApplicationWillResignActiveNotification object:nil];
    }
    return self;
}

- (void)dealloc {
    [_playbackDisplayLink invalidate];
    for (UIScrollView *scroll in _observedScrollViews) [scroll removeObserver:self forKeyPath:@"contentOffset" context:&MarklinePlaybackViewportContext];
    [NSNotificationCenter.defaultCenter removeObserver:self];
}

- (void)setBuildDemandHandler:(void (^)(BOOL))handler {
    if (!NSThread.isMainThread) return;
    _buildDemandHandler = [handler copy];
    self.hasBuildDemand = NO;
    [self updateBuildDemand];
}

- (void)updateBuildDemand {
    if (!self.buildDemandHandler) return;
    const BOOL active = !self.playbackPaused && self.window && self.applicationActive && [self isInViewport];
    // Just-in-time refill follows visible playback and observed pipeline cost,
    // not input cadence or raw units in hidden columns.
    double leadSeconds = _buildBudget.leadSeconds();
#if MARKLINE_STREAM_PROFILING_ENABLED
    if (self.ml_refillLeadSecondsOverride) leadSeconds = self.ml_refillLeadSecondsOverride.doubleValue;
#endif
    const BOOL needed = !self.playbackEnabled || (active && !self.pendingUpdate &&
        [self.contentView advancePlaybackProgress:_playbackFrame.progress budget:self.playbackRate * leadSeconds] >= _playbackFrame.total);
    if (self.hasBuildDemand && self.lastBuildDemand == needed) return;
    self.hasBuildDemand = YES;
    self.lastBuildDemand = needed;
    self.buildDemandHandler(needed);
}

- (BOOL)isPlaying { return self.currentDocument && !_playbackFrame.complete; }

- (BOOL)isFading { return self.textFadeEnabled && _textFade.active(); }
- (BOOL)isPlaybackComplete { return self.sourceFinished && !self.isPlaying && !self.pendingUpdate && !self.isFading; }
- (void)setTextFadeEnabled:(BOOL)enabled {
    if (!NSThread.isMainThread || _textFadeEnabled == enabled) return;
    _textFadeEnabled = enabled;
    if (!enabled) _textFade.reset(_playbackFrame.sourceEnd);
    [self updatePresentation];
}
- (void)setTextFadeDuration:(NSTimeInterval)duration {
    if (!NSThread.isMainThread || !std::isfinite(duration) || duration <= 0) return;
    _textFadeDuration = duration; [self updatePresentation];
}

- (CGFloat)bodyDisplayHeight {
    return self.playbackEnabled && !_playbackFrame.complete ? MAX(_playbackFrame.contentHeight, self.minimumPlaybackHeight) : self.currentDocument.height;
}

- (BOOL)loadingIndicatorVisible {
    // Loading means the reveal buffer is empty, not that playback is unfinished.
    return self.loadingIndicatorEnabled && self.playbackEnabled && !self.playbackPaused &&
        self.currentDocument && !self.sourceFinished && !self.isPlaying && !self.pendingUpdate;
}

- (CGRect)loadingIndicatorRect {
    if (!self.loadingIndicatorVisible) return CGRectNull;
    const auto& caret = _playbackFrame.trailingCaret;
    const CGFloat diameter = 6, gap = 4;
    const CGFloat lineHeight = MAX(diameter, _playbackFrame.hasTrailingCaret ? caret.height : self.currentDocument.param.fontSize);
    const CGFloat width = self.bounds.size.width > 0 ? self.bounds.size.width : self.documentWidth;
    const BOOL rtl = _playbackFrame.trailingRightToLeft;
    CGFloat x = _playbackFrame.hasTrailingCaret ? caret.x : 0;
    CGFloat y = _playbackFrame.hasTrailingCaret ? caret.y : 0;
    x += rtl ? -gap - diameter : gap;
    if (_playbackFrame.trailingBlockContainerId.empty() && (x < 0 || x + diameter > width)) {
        x = rtl ? MAX(0, width - diameter) : 0;
        y += lineHeight;
    }
    CGRect rect = CGRectMake(x, y + (lineHeight - diameter) / 2, diameter, diameter);
    if (!_playbackFrame.trailingBlockContainerId.empty()) {
        NSString *identifier = [NSString stringWithUTF8String:_playbackFrame.trailingBlockContainerId.c_str()];
        rect = [self.contentView playbackOverlayRect:rect blockIdentifier:identifier];
    }
    return rect;
}

- (CGFloat)displayHeight {
    const CGRect dot = self.loadingIndicatorRect;
    return CGRectIsNull(dot) ? self.bodyDisplayHeight : MAX(self.bodyDisplayHeight, CGRectGetMaxY(dot));
}

- (void)setLoadingIndicatorEnabled:(BOOL)enabled {
    if (!NSThread.isMainThread || _loadingIndicatorEnabled == enabled) return;
    _loadingIndicatorEnabled = enabled;
    [self updatePresentation];
}

- (void)setLoadingIndicatorColor:(UIColor *)color {
    if (!NSThread.isMainThread) return;
    _loadingIndicatorColor = color;
    [self updateLoadingIndicator];
}

- (void)updateLoadingIndicator {
    const CGRect rect = self.loadingIndicatorRect;
    const BOOL visible = !CGRectIsNull(rect) && self.window && self.applicationActive && !self.hidden && [self isInViewport];
    if (!visible) { self.loadingLayer.hidden = YES; [self.loadingLayer removeAllAnimations]; return; }
    if (!self.loadingLayer) { self.loadingLayer = [CAShapeLayer layer]; [self.layer addSublayer:self.loadingLayer]; }
    [CATransaction begin]; [CATransaction setDisableActions:YES];
    self.loadingLayer.hidden = NO;
    self.loadingLayer.frame = rect;
    self.loadingLayer.path = [UIBezierPath bezierPathWithOvalInRect:CGRectMake(0, 0, rect.size.width, rect.size.height)].CGPath;
    self.loadingLayer.fillColor = (self.loadingIndicatorColor ?: self.currentDocument.param.foregroundColor).CGColor;
    [CATransaction commit];
    const BOOL animate = !self.playbackPaused && !UIAccessibilityIsReduceMotionEnabled();
    if (!animate) [self.loadingLayer removeAllAnimations];
    else if (![self.loadingLayer animationForKey:@"breathing"]) {
        CABasicAnimation *animation = [CABasicAnimation animationWithKeyPath:@"opacity"];
        animation.fromValue = @1; animation.toValue = @0.3; animation.duration = 0.4;
        animation.autoreverses = YES; animation.repeatCount = HUGE_VALF;
        [self.loadingLayer addAnimation:animation forKey:@"breathing"];
    }
}

- (CGSize)intrinsicContentSize { return CGSizeMake(self.currentDocument.width, self.displayHeight); }

- (void)setPlaybackRate:(double)rate {
    if (!NSThread.isMainThread) return;
    _playbackRate = std::isfinite(rate) && rate > 0 ? MIN(rate, 10000) : 60;
    [self updateBuildDemand];
}

- (void)setPlaybackEnabled:(BOOL)enabled {
    if (!NSThread.isMainThread || _playbackEnabled == enabled) return;
    _playbackEnabled = enabled;
    self.minimumPlaybackHeight = 0;
    [self.contentView cancelSelection];
    [self.contentView clearSearchHighlights];
    if (!enabled) [self showAll];
    else if (self.currentDocument) { self.playbackFrame = self.currentDocument.document->playbackFrame(0, -1, false); [self updatePresentation]; }
}

- (void)setPlaybackPaused:(BOOL)paused {
    if (!NSThread.isMainThread) return;
    _playbackPaused = paused;
    [self updatePresentation];
}

- (void)bindDocument:(MarklineDocument *)document {
    if (!NSThread.isMainThread || !document.document) return;
    [self stopClock];
    self.pendingUpdate = nil;
    self.lastRevision = 0;
    self.sourceFinished = YES;
    self.completionNotified = NO;
#if MARKLINE_STREAM_PROFILING_ENABLED
    self.installedRevision = 0;
#endif
    [self installDocument:document resumeSource:-1];
}

- (void)installDocument:(MarklineDocument *)document resumeSource:(int)source {
    [self installDocument:document resumeSource:source idleBudget:0];
}

- (void)installDocument:(MarklineDocument *)document resumeSource:(int)source idleBudget:(double)budget {
    self.idleSince = 0;
    const NSTimeInterval mountStartedAt = CACurrentMediaTime();
    if (source < 0) {
        _textFade.reset();
#if MARKLINE_STREAM_PROFILING_ENABLED
        self.observedFirstUnit = NO;
        self.observedFinalUnit = NO;
#endif
    }
    // Resume by source position so newly appended revisions do not replay visible rows.
    // A completed prefix includes trailing block spacing that is absent from its last row.
    self.minimumPlaybackHeight = source >= 0 && self.currentDocument ? MIN(self.displayHeight, document.height) : 0;
    self.currentDocument = document;
    const CGFloat width = document.param.maxWidth;
    self.documentWidth = std::isfinite(width) && width > 0 ? width : document.width;
    if (self.contentView) [self.contentView bindPlaybackDocument:document];
    else {
        self.contentView = [[MarklineView alloc] initWithDocument:document];
        [self addSubview:self.contentView];
        __weak MarklinePlaybackView *weakSelf = self;
        self.contentView.playbackGeometryDidChangeHandler = ^{ [weakSelf updatePresentation]; };
        self.contentView.documentBoundHandler = ^(MarklineDocument *rebuilt) {
            MarklinePlaybackView *view = weakSelf;
            if (!view.currentDocument || view.currentDocument.document == rebuilt.document) return;
            // Resource/appearance relayout must not reveal the pending stream revision.
            const BOOL wasPlaying = view.isPlaying;
            const int source = view->_playbackFrame.sourceEnd;
            const CGFloat visibleHeight = view.displayHeight;
            view.currentDocument = rebuilt;
            view.documentWidth = rebuilt.param.maxWidth;
            view.minimumPlaybackHeight = wasPlaying ? MIN(visibleHeight, rebuilt.height) : 0;
            view.playbackFrame = rebuilt.document->playbackFrame(view.playbackEnabled && wasPlaying ? 0 : INFINITY, wasPlaying ? source : -1, false);
            [view updatePresentation];
        };
    }
    self.contentView.summaryLineLimit = 0;
    self.playbackFrame = document.document->playbackFrame(self.playbackEnabled ? 0 : INFINITY, source, false);
    // Closing a pending span can reveal more than one frame of text. Spend
    // only the idle budget, then pace the rest from this advance, so the first
    // callback cannot award a second, overlapping frame of time.
    if (budget > 0 && !_playbackFrame.complete && self.playbackEnabled && !self.playbackPaused &&
        self.applicationActive && [self isInViewport]) {
        const double progress = [self.contentView advancePlaybackProgress:_playbackFrame.progress budget:budget];
        if (progress > _playbackFrame.progress) {
            self.playbackFrame = document.document->playbackFrame(progress, -1, false);
            if (!_playbackFrame.complete) self.idleAdvanceTime = CACurrentMediaTime();
        }
    }
    if (source == INT_MAX) _textFade.reset(_playbackFrame.sourceEnd);
#if MARKLINE_STREAM_PROFILING_ENABLED
    [self observeEvent:MLPlaybackDiagnosticInstalled revision:self.installedRevision];
#endif
    [self updatePresentation];
    _buildBudget.observeMount(CACurrentMediaTime() - mountStartedAt);
}

- (BOOL)applyStreamUpdate:(MarklineStreamUpdate *)update replacingContent:(BOOL)replacing {
    if (!NSThread.isMainThread || !update.isPublished || !update.document.document || update.revision <= self.lastRevision) return NO;
    self.lastRevision = update.revision;
#if MARKLINE_STREAM_PROFILING_ENABLED
    self.observedFinalUnit = NO;
#endif
    self.completionNotified = NO;
    self.sourceFinished = update.isFinal;
    const BOOL append = self.currentDocument && update.document.document->sourceExtends(*self.currentDocument.document);
    if (replacing || !append) _buildBudget = md::PlaybackBuildBudget();
    if (update.document.ml_streamBuildStartedAt > 0)
        _buildBudget.observePreparation(CACurrentMediaTime() - update.document.ml_streamBuildStartedAt);
    if (replacing || !append || !self.currentDocument) {
#if MARKLINE_STREAM_PROFILING_ENABLED
        if (self.pendingUpdate) [self observeEvent:MLPlaybackDiagnosticDiscarded revision:self.pendingUpdate.revision];
        self.installedRevision = update.revision;
#endif
        self.pendingUpdate = nil;
        [self installDocument:update.document resumeSource:-1];
    } else if (self.isPlaying && self.playbackEnabled) {
#if MARKLINE_STREAM_PROFILING_ENABLED
        if (self.pendingUpdate) [self observeEvent:MLPlaybackDiagnosticDiscarded revision:self.pendingUpdate.revision];
#endif
        self.pendingUpdate = update;
#if MARKLINE_STREAM_PROFILING_ENABLED
        [self observeEvent:MLPlaybackDiagnosticBuffered revision:update.revision];
#endif
    } else {
        const int offset = _playbackFrame.sourceEnd;
#if MARKLINE_STREAM_PROFILING_ENABLED
        if (self.pendingUpdate) [self observeEvent:MLPlaybackDiagnosticDiscarded revision:self.pendingUpdate.revision];
        self.installedRevision = update.revision;
#endif
        double budget = 0;
        if (self.usesIdlePlaybackBudget && self.idleSince > 0 && !self.pendingUpdate && offset > 0 &&
            _playbackFrame.complete && self.playbackEnabled && !self.playbackPaused && !self.isFading) {
            budget = MIN(CACurrentMediaTime() - self.idleSince, 1.0 / [self effectivePlaybackFPS]) * self.playbackRate;
        }
        self.pendingUpdate = nil;
        [self installDocument:update.document resumeSource:offset idleBudget:budget];
    }
    [self updateBuildDemand];
    return YES;
}

- (void)advancePlayback:(NSTimeInterval)elapsed {
    if (!NSThread.isMainThread || !self.playbackEnabled || self.playbackPaused || (!self.isPlaying && !self.isFading) || !std::isfinite(elapsed) || elapsed <= 0) return;
    _textFade.advance(elapsed);
    if (!self.isPlaying) { [self updatePresentation]; return; }
    double budget = MIN(elapsed, 0.15) * self.playbackRate;
    // At most two segments per tick; callbacks may enqueue further publications.
    for (int segment = 0; segment < 2; ++segment) {
        double remaining = 0;
        const double progress = [self.contentView advancePlaybackProgress:_playbackFrame.progress budget:budget
            remainingBudget:self.pendingUpdate ? &remaining : nullptr];
        if (progress < _playbackFrame.nextProgress) { _playbackFrame.progress = progress; if (self.isFading) [self updatePresentation]; else [self updateBuildDemand]; return; }
        self.playbackFrame = self.currentDocument.document->playbackFrame(progress, -1, false);
        if (!_playbackFrame.complete || !self.pendingUpdate) { [self updatePresentation]; return; }
#if MARKLINE_STREAM_PROFILING_ENABLED
        self.installedRevision = self.pendingUpdate.revision;
#endif
        MarklineDocument *next = self.pendingUpdate.document;
        const int offset = _playbackFrame.sourceEnd;
        const uint64_t revision = self.lastRevision;
        self.pendingUpdate = nil;
        [self installDocument:next resumeSource:offset];
        // Never spend old-content budget after a callback pauses or replaces it.
        if (remaining <= 0 || self.currentDocument != next || self.lastRevision != revision ||
            _playbackFrame.sourceEnd < offset || !self.playbackEnabled || self.playbackPaused || !self.isPlaying) return;
        budget = remaining;
    }
}

- (void)showAll {
    if (!NSThread.isMainThread) return;
    [self stopClock];
    if (self.pendingUpdate) {
#if MARKLINE_STREAM_PROFILING_ENABLED
        self.installedRevision = self.pendingUpdate.revision;
#endif
        MarklineDocument *next = self.pendingUpdate.document;
        self.pendingUpdate = nil;
        [self installDocument:next resumeSource:INT_MAX];
        return;
    }
    if (self.currentDocument) self.playbackFrame = self.currentDocument.document->playbackFrame(INFINITY, -1, false);
    _textFade.reset(_playbackFrame.sourceEnd);
    [self updatePresentation];
}

- (NSString *)accessibilityLabel {
    if (!self.playbackEnabled || (!self.isPlaying && !self.isFading)) return nil;
    const auto frame = self.currentDocument.document->playbackFrame(_playbackFrame.progress);
    return [[NSString alloc] initWithBytes:frame.text.data() length:frame.text.size() encoding:NSUTF8StringEncoding] ?: @"";
}

- (void)updatePresentation {
    // Prime one ordered content unit without waiting for the first display tick.
    // frame(0) remains a zero-progress query; paused views still reveal nothing.
    if (self.currentDocument && self.playbackEnabled && !self.playbackPaused &&
        _playbackFrame.progress == 0 && !_playbackFrame.complete &&
        std::isfinite(_playbackFrame.nextProgress) && _playbackFrame.nextProgress > 0) {
        const double progress = [self.contentView advancePlaybackProgress:0 budget:_playbackFrame.nextProgress];
        self.playbackFrame = self.currentDocument.document->playbackFrame(progress, -1, false);
        // The primed unit must be visible now, rather than start a zero-alpha fade.
        _textFade.reset(_playbackFrame.sourceEnd);
    }
    // A viewport or pause notification after completion must not reconstruct
    // the playback index just to sample a finished fade.
    if (self.currentDocument && !(self.completionNotified && self.isPlaybackComplete)) {
        const BOOL enabled = self.textFadeEnabled && self.playbackEnabled && !UIAccessibilityIsReduceMotionEnabled();
        const auto visual = self.currentDocument.document->playbackFrame(_playbackFrame.progress, -1, false,
            enabled ? _textFade.querySource() : std::numeric_limits<int>::max());
        _textFade.observe(visual, enabled, self.textFadeDuration);
    }
    // Reveal one immutable publication; unrevealed text is neither interactive nor accessible.
    const BOOL revealing = self.playbackEnabled && (self.isPlaying || self.isFading);
    self.contentView.userInteractionEnabled = !revealing;
    self.contentView.accessibilityElementsHidden = revealing;
    self.isAccessibilityElement = revealing;

    [self.contentView applyPlaybackFrame:revealing ? &_playbackFrame : nullptr];
    if (revealing) {
        if (!self.revealMask) self.revealMask = [CAShapeLayer layer];
        CGMutablePathRef path = CGPathCreateMutable();
        for (const auto& rect : _playbackFrame.chromeClips.empty() ? _playbackFrame.clips : _playbackFrame.chromeClips) CGPathAddRect(path, nullptr, CGRectMake(rect.x, rect.y, rect.width, rect.height));
        [CATransaction begin]; [CATransaction setDisableActions:YES];
        self.revealMask.path = path;
        self.contentView.layer.mask = self.revealMask;
        [CATransaction commit]; CGPathRelease(path);
    } else self.contentView.layer.mask = nil;
    [self.contentView applyPlaybackTextFade:_textFade];
    [self updateLoadingIndicator];
    const BOOL loadingChanged = self.notifiedLoading != self.loadingIndicatorVisible || !CGRectEqualToRect(self.notifiedLoadingRect, self.loadingIndicatorRect);
    self.notifiedLoading = self.loadingIndicatorVisible; self.notifiedLoadingRect = self.loadingIndicatorRect;
    const BOOL heightChanged = !std::isfinite(self.notifiedHeight) || fabs(self.notifiedHeight - self.displayHeight) > 0.01;
    const BOOL stateChanged = self.notifiedPlaying != self.isPlaying || self.notifiedFading != self.isFading;
    if (heightChanged) { [self invalidateIntrinsicContentSize]; [self setNeedsLayout]; }
    if (self.displayHeight > self.paintedHeight) [self.contentView setNeedsDisplayInRect:CGRectMake(0, MAX(0, self.paintedHeight - 1), self.bounds.size.width, self.displayHeight - self.paintedHeight + 2)];
    self.paintedHeight = self.displayHeight;
    if (self.replayCursorHandler) self.replayCursorHandler(_playbackFrame.sourceEnd, _playbackFrame.complete);
    [self updateClock];
    if (heightChanged || stateChanged) {
        self.notifiedHeight = self.displayHeight;
        self.notifiedPlaying = self.isPlaying; self.notifiedFading = self.isFading;
        if (self.playbackChangeHandler) self.playbackChangeHandler(self.isPlaying, self.displayHeight);
    }
#if MARKLINE_STREAM_PROFILING_ENABLED
    [self observeBuffer];
    // Logical reveal checkpoints, not GPU/screen-present timestamps.
    if (!self.observedFirstUnit && _playbackFrame.sourceEnd > 0) {
        self.observedFirstUnit = YES;
        [self observeEvent:MLPlaybackDiagnosticFirstUnitRevealed revision:self.installedRevision];
    }
    if (!self.observedFinalUnit && self.sourceFinished && _playbackFrame.complete && !self.pendingUpdate) {
        self.observedFinalUnit = YES;
        [self observeEvent:MLPlaybackDiagnosticFinalUnitRevealed revision:self.installedRevision];
    }
#endif
    if ((heightChanged || stateChanged || loadingChanged) && [self.delegate respondsToSelector:@selector(playbackViewDidChangePresentation:)])
        [self.delegate playbackViewDidChangePresentation:self];
    if (self.isPlaybackComplete && !self.completionNotified) {
        self.completionNotified = YES;
        // Only stream-owned presentations reach a terminal revision. Keep
        // the immutable display snapshot: replay can rebuild its own index.
        if (self.lastRevision && self.currentDocument.document)
            self.currentDocument.document->discardPlaybackCaches();
#if MARKLINE_STREAM_PROFILING_ENABLED
        [self observeEvent:MLPlaybackDiagnosticPresentationCompleted revision:self.installedRevision];
#endif
        if (self.playbackCompletionHandler) self.playbackCompletionHandler();
        if ([self.delegate respondsToSelector:@selector(playbackViewDidComplete:)]) [self.delegate playbackViewDidComplete:self];
    }
}

- (void)stopClock {
    [self.playbackDisplayLink invalidate];
    self.playbackDisplayLink = nil;
    self.lastTick = 0;
    self.idleAdvanceTime = 0;
}

- (NSInteger)effectivePlaybackFPS {
    return self.playbackFramesPerSecond == 20 || self.playbackFramesPerSecond == 30 ? self.playbackFramesPerSecond : 60;
}

- (void)updateClock {
    if (self.usesIdlePlaybackBudget && self.currentDocument && _playbackFrame.complete &&
        self.playbackEnabled && !self.playbackPaused && !self.isFading && !self.sourceFinished &&
        self.applicationActive && [self isInViewport]) {
        if (self.idleSince == 0) self.idleSince = CACurrentMediaTime();
    } else {
        self.idleSince = 0;
    }
    [self updateLoadingIndicator];
    [self updateBuildDemand];
    if (!self.playbackEnabled || (!self.isPlaying && !self.isFading) || self.playbackPaused || !self.window || !self.applicationActive || ![self isInViewport] || UIAccessibilityIsReduceMotionEnabled()) {
        [self stopClock];
        if (self.isPlaying && UIAccessibilityIsReduceMotionEnabled()) [self showAll];
        return;
    }
    if (self.playbackDisplayLink) return;
    self.lastTick = 0;
    __weak MarklinePlaybackView *weakSelf = self;
    MarklinePlaybackClock *clock = [MarklinePlaybackClock new];
    clock.tick = ^(CADisplayLink *link) {
        MarklinePlaybackView *view = weakSelf;
        if (!view) { [link invalidate]; return; }
        NSTimeInterval elapsed;
        if (view.idleAdvanceTime > 0) {
            const NSTimeInterval now = CACurrentMediaTime();
            elapsed = now - view.idleAdvanceTime;
            view.idleAdvanceTime = now;
        } else {
            elapsed = view.lastTick > 0 ? link.timestamp - view.lastTick :
                MAX(link.duration, link.targetTimestamp - link.timestamp);
            view.lastTick = link.timestamp;
        }
        if (view.playbackTickHandler) view.playbackTickHandler(elapsed);
        [view advancePlayback:elapsed];
    };
    self.playbackDisplayLink = [CADisplayLink displayLinkWithTarget:clock selector:@selector(displayLinkDidFire:)];
    self.playbackDisplayLink.preferredFramesPerSecond = [self effectivePlaybackFPS];
    [self.playbackDisplayLink addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
}

- (void)applicationStateChanged:(NSNotification *)notification {
    self.applicationActive = [notification.name isEqualToString:UIApplicationDidBecomeActiveNotification];
    [self updateClock];
}

- (BOOL)isInViewport {
    if (self.hidden || !self.window) return NO;
    CGRect visible = [self convertRect:CGRectMake(0, 0, self.bounds.size.width, MAX(1, self.bounds.size.height)) toView:self.window];
    visible = CGRectIntersection(visible, self.window.bounds);
    for (UIView *view = self.superview; view; view = view.superview) {
        if (view.hidden) return NO;
        if (view.clipsToBounds) visible = CGRectIntersection(visible, [view convertRect:view.bounds toView:self.window]);
    }
    return !CGRectIsNull(visible) && !CGRectIsEmpty(visible);
}

- (void)didMoveToWindow {
    [super didMoveToWindow];
    for (UIScrollView *scroll in self.observedScrollViews) [scroll removeObserver:self forKeyPath:@"contentOffset" context:&MarklinePlaybackViewportContext];
    self.observedScrollViews = [NSHashTable weakObjectsHashTable];
    if (self.window) for (UIView *view = self.superview; view; view = view.superview) if ([view isKindOfClass:UIScrollView.class]) {
        UIScrollView *scroll = (UIScrollView *)view;
        [self.observedScrollViews addObject:scroll];
        [scroll addObserver:self forKeyPath:@"contentOffset" options:0 context:&MarklinePlaybackViewportContext];
    }
    [self updateClock];
}

- (void)observeValueForKeyPath:(NSString *)keyPath ofObject:(id)object change:(NSDictionary *)change context:(void *)context {
    if (context == &MarklinePlaybackViewportContext) [self updateClock];
    else [super observeValueForKeyPath:keyPath ofObject:object change:change context:context];
}

- (void)setHidden:(BOOL)hidden { [super setHidden:hidden]; [self updateClock]; }

- (void)layoutSubviews {
    [super layoutSubviews];
    if (self.isPlaying && self.bounds.size.width > 0 && fabs(self.bounds.size.width - self.documentWidth) > 0.5) [self showAll];
    self.contentView.frame = CGRectMake(0, 0, self.bounds.size.width, MAX(self.currentDocument.height, self.displayHeight));
    // Changing the clipping height need not resize the document itself.
    [self.contentView updateVisiblePaintRect];
    [self updateClock];
}

- (UIView *)hitTest:(CGPoint)point withEvent:(UIEvent *)event {
    UIView *hit = [super hitTest:point withEvent:event];
    return hit && self.playbackEnabled && (self.isPlaying || self.isFading) ? self : hit;
}

- (void)releaseContent {
    if (!NSThread.isMainThread) return;
    self.idleSince = 0;
    [self stopClock];
#if MARKLINE_STREAM_PROFILING_ENABLED
    if (self.pendingUpdate) [self observeEvent:MLPlaybackDiagnosticDiscarded revision:self.pendingUpdate.revision];
#endif
    self.pendingUpdate = nil;
    self.contentView.playbackGeometryDidChangeHandler = nil;
    [self.loadingLayer removeFromSuperlayer]; self.loadingLayer = nil;
    [self.contentView removeFromSuperview];
    self.contentView = nil;
    self.currentDocument = nil;
    self.minimumPlaybackHeight = 0;
    self.playbackFrame = md::PlaybackFrame();
    _textFade.reset();
    self.sourceFinished = NO;
    self.lastRevision = 0;
    [self updatePresentation];
}
@end
