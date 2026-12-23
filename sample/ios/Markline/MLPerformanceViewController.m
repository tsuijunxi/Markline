//
//  MLPerformanceViewController.m
//  Markline
//
//  Created by tsuijunxi on 13/4/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MLPerformanceViewController.h"
#import <Markline/Markline.h>
#import "MLSampleTheme.h"
#import <QuartzCore/QuartzCore.h>
#include <math.h>

@interface MLStreamScrollClock : NSObject
@property (nonatomic, copy) void (^tick)(CADisplayLink *);
- (void)displayLinkDidFire:(CADisplayLink *)link;
@end

@implementation MLStreamScrollClock
- (void)displayLinkDidFire:(CADisplayLink *)link { self.tick(link); }
@end

@interface MLPerformanceViewController () <UIScrollViewDelegate>
@property (nonatomic, strong) UIScrollView *scrollView;
@property (nonatomic, strong) UIStackView *reuseControls;
@property (nonatomic, strong) UISwitch *reuseSwitch;
@property (nonatomic, strong) UILabel *profileLabel;
@property (nonatomic, strong) MarklinePlaybackView *marklineView;
@property (nonatomic, strong) UISwitch *playbackSwitch;
@property (nonatomic, strong) UISegmentedControl *speedControl;
@property (nonatomic, strong) UIButton *playbackPauseButton;
@property (nonatomic, strong) UILabel *playbackStatus;
@property (nonatomic, assign) BOOL receivedFinal;
@property (nonatomic, strong) MarklineParam *param;
@property (nonatomic, strong) MarklineStream *stream;
@property (nonatomic, copy) NSArray<NSString *> *chunks;
@property (nonatomic, assign) NSUInteger nextChunkIndex;
@property (nonatomic, strong, nullable) NSTimer *timer;
@property (nonatomic, assign) BOOL awaitingUpdate;
@property (nonatomic, assign) NSUInteger profileSampleCount;
@property (nonatomic, assign) NSTimeInterval accumulatedBuildDuration;
@property (nonatomic, strong) NSMutableDictionary<NSNumber *, NSString *> *comparisonSummaries;
@property (nonatomic, assign) BOOL followingLatestContent;
@property (nonatomic, strong) CADisplayLink *followDisplayLink;
@property (nonatomic, assign) CFTimeInterval lastFollowTick;
@end

@implementation MLPerformanceViewController

- (void)viewDidLoad {
    [super viewDidLoad];
    self.title = @"流式渲染";
    if (@available(iOS 13.0, *)) self.view.backgroundColor = UIColor.systemBackgroundColor;
    else self.view.backgroundColor = UIColor.whiteColor;
    self.navigationItem.rightBarButtonItems = @[
        [[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemPlay target:self action:@selector(startStreaming)],
        [[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemPause target:self action:@selector(pauseStreaming)],
        [[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemRefresh target:self action:@selector(resetStreaming)]
    ];

    self.scrollView = [[UIScrollView alloc] init];
    self.scrollView.alwaysBounceVertical = YES;
    self.scrollView.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
    self.scrollView.delegate = self;
    [self.view addSubview:self.scrollView];

    UILabel *reuseLabel = [[UILabel alloc] init];
    reuseLabel.text = @"RenderNode 复用";
    reuseLabel.font = [UIFont systemFontOfSize:14.0];
    self.reuseSwitch = [[UISwitch alloc] init];
    self.reuseSwitch.on = YES;
    [self.reuseSwitch addTarget:self action:@selector(reuseModeChanged:) forControlEvents:UIControlEventValueChanged];
    UIStackView *reuseRow = [[UIStackView alloc] initWithArrangedSubviews:@[reuseLabel, self.reuseSwitch]];
    reuseRow.alignment = UIStackViewAlignmentCenter;
    UILabel *playbackLabel = [[UILabel alloc] init];
    playbackLabel.text = @"平滑播放";
    playbackLabel.font = reuseLabel.font;
    self.playbackSwitch = [[UISwitch alloc] init];
    self.playbackSwitch.on = YES;
    [self.playbackSwitch addTarget:self action:@selector(playbackModeChanged) forControlEvents:UIControlEventValueChanged];
    UIStackView *playbackRow = [[UIStackView alloc] initWithArrangedSubviews:@[playbackLabel, self.playbackSwitch]];
    playbackRow.alignment = UIStackViewAlignmentCenter;
    self.speedControl = [[UISegmentedControl alloc] initWithItems:@[@"慢速", @"正常", @"快速"]];
    self.speedControl.selectedSegmentIndex = 1;
    [self.speedControl addTarget:self action:@selector(playbackSpeedChanged) forControlEvents:UIControlEventValueChanged];
    self.playbackPauseButton = [UIButton buttonWithType:UIButtonTypeSystem];
    [self.playbackPauseButton setTitle:@"暂停播放" forState:UIControlStateNormal];
    [self.playbackPauseButton addTarget:self action:@selector(togglePlaybackPause) forControlEvents:UIControlEventTouchUpInside];
    UIButton *showAll = [UIButton buttonWithType:UIButtonTypeSystem];
    [showAll setTitle:@"显示全部" forState:UIControlStateNormal];
    [showAll addTarget:self action:@selector(showAllPlayback) forControlEvents:UIControlEventTouchUpInside];
    UIStackView *commands = [[UIStackView alloc] initWithArrangedSubviews:@[self.playbackPauseButton, showAll]];
    commands.distribution = UIStackViewDistributionFillEqually;
    self.playbackStatus = [[UILabel alloc] init];
    self.playbackStatus.font = [UIFont systemFontOfSize:12.0];
    self.playbackStatus.numberOfLines = 2;
    self.reuseControls = [[UIStackView alloc] initWithArrangedSubviews:@[reuseRow, playbackRow, self.speedControl, commands, self.playbackStatus]];
    self.reuseControls.axis = UILayoutConstraintAxisVertical;
    self.reuseControls.spacing = 6.0;
    [self.view addSubview:self.reuseControls];
    self.comparisonSummaries = [NSMutableDictionary dictionary];

    self.profileLabel = [[UILabel alloc] init];
    if (@available(iOS 13.0, *)) self.profileLabel.font = [UIFont monospacedSystemFontOfSize:12 weight:UIFontWeightRegular];
    else self.profileLabel.font = [UIFont fontWithName:@"Menlo-Regular" size:12.0];
    self.profileLabel.numberOfLines = 0;
    if (@available(iOS 13.0, *)) self.profileLabel.textColor = UIColor.secondaryLabelColor;
    else self.profileLabel.textColor = UIColor.darkGrayColor;
    [self.scrollView addSubview:self.profileLabel];

    [self resetStreaming];
}

- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    const CGFloat previousContentY = CGRectGetMinY(self.marklineView.frame);
    const CGPoint previousOffset = self.scrollView.contentOffset;
    const BOOL readingBody = previousContentY > 0 && previousOffset.y >= previousContentY;
    const CGFloat width = CGRectGetWidth(self.view.bounds);
    CGFloat controlsHeight = [self.reuseControls systemLayoutSizeFittingSize:CGSizeMake(width - 32.0, UILayoutFittingCompressedSize.height) withHorizontalFittingPriority:UILayoutPriorityRequired verticalFittingPriority:UILayoutPriorityFittingSizeLevel].height;
    self.reuseControls.frame = CGRectMake(16.0, self.view.safeAreaInsets.top + 8.0, width - 32.0, controlsHeight);
    const CGFloat scrollTop = CGRectGetMaxY(self.reuseControls.frame) + 8.0;
    self.scrollView.frame = CGRectMake(0.0, scrollTop, width, MAX(0.0, CGRectGetHeight(self.view.bounds) - scrollTop - self.view.safeAreaInsets.bottom));
    const CGFloat profileHeight = MAX(110.0, [self.profileLabel sizeThatFits:CGSizeMake(width - 32.0, CGFLOAT_MAX)].height);
    self.profileLabel.frame = CGRectMake(16.0, 16.0, width - 32.0, profileHeight);
    const CGFloat contentHeight = MAX(1.0, self.marklineView.displayHeight);
    self.marklineView.frame = CGRectMake(16.0, CGRectGetMaxY(self.profileLabel.frame) + 12.0, width - 32.0, contentHeight);
    self.scrollView.contentSize = CGSizeMake(width, CGRectGetMaxY(self.marklineView.frame) + 24.0);
    const CGFloat contentShift = CGRectGetMinY(self.marklineView.frame) - previousContentY;
    if (readingBody && fabs(contentShift) > 0.01) {
        // Diagnostic-label wrapping must not move the body beneath the reader.
        const CGFloat offset = MAX(-self.scrollView.adjustedContentInset.top, MIN([self latestContentOffsetY], previousOffset.y + contentShift));
        self.scrollView.contentOffset = CGPointMake(previousOffset.x, offset);
    }
    [self scrollToLatestContent];
}

- (void)startStreaming {
    if (self.timer || self.stream.isClosed) return;
    self.timer = [NSTimer scheduledTimerWithTimeInterval:0.8 target:self selector:@selector(appendNextChunk) userInfo:nil repeats:YES];
    [self.timer fire];
    [self updatePlaybackStatus];
}

- (void)viewDidDisappear:(BOOL)animated {
    [super viewDidDisappear:animated];
    [self pauseStreaming];
    [self stopFollowingClock];
    self.marklineView.playbackPaused = YES;
    [self updatePlaybackStatus];
}

- (void)pauseStreaming {
    [self.timer invalidate];
    self.timer = nil;
    [self updatePlaybackStatus];
}

- (void)resetStreaming {
    [self stopFollowingClock];
    self.followingLatestContent = NO;
    [self pauseStreaming];
    [self.stream cancel];
    self.nextChunkIndex = 0;
    self.awaitingUpdate = NO;
    self.receivedFinal = NO;
    self.profileSampleCount = 0;
    self.accumulatedBuildDuration = 0.0;
    [self.comparisonSummaries removeObjectForKey:@(self.reuseSwitch.isOn)];
    self.chunks = [self chunksForSource:[self streamingSource] targetLength:240];

    const CGFloat width = MAX(1.0, CGRectGetWidth(self.view.bounds) - 32.0);
    self.param = [[MarklineParam alloc] init];
    self.param.content = @"流式输出准备中…";
    self.param.maxWidth = width;
    self.param.fontName = @"PingFangSC";
    self.param.fontSize = 16.0;
    self.param.lineSpace = 0.35;
    self.param.align = MarklineAlignNatural;
    self.param.enableSemanticContentRightToLeft = NO;
    self.param.allowedCustomHTMLTags = @[@"stream-badge"];
    self.param.generatefunc = ^CustomViewParam *(NSString *name, NSDictionary<NSString *, NSString *> *attributes) {
        if (![name isEqualToString:@"stream-badge"]) return nil;
        CustomViewParam *custom = [[CustomViewParam alloc] init];
        custom.layoutFunc = ^(NSDictionary *info, double *width, double *height, double *depth) {
            UIFont *font = [UIFont systemFontOfSize:13.0 weight:UIFontWeightMedium];
            *width = 104.0;
            *height = (24.0 - ceil(font.lineHeight)) * 0.5 + font.ascender;
            *depth = 24.0 - *height;
        };
        custom.renderFunc = ^UIView *(NSDictionary *info, double width, double height, double depth) {
            UIView *badge = [[UIView alloc] initWithFrame:CGRectMake(0, 0, width, height + depth)];
            UIFont *font = [UIFont systemFontOfSize:13.0 weight:UIFontWeightMedium];
            CGFloat textHeight = ceil(font.lineHeight);
            UILabel *label = [[UILabel alloc] initWithFrame:CGRectMake(0, (height + depth - textHeight) * 0.5, width, textHeight)];
            label.text = info[@"content"] ?: @"原生状态标签";
            label.font = font;
            label.textAlignment = NSTextAlignmentCenter;
            label.textColor = [UIColor colorWithRed:0.08 green:0.40 blue:0.31 alpha:1.0];
            badge.backgroundColor = MLSampleBadgeBackground();
            badge.layer.cornerRadius = 4.0;
            badge.layer.masksToBounds = YES;
            badge.accessibilityIdentifier = @"stream-demo-badge";
            [badge addSubview:label];
            return badge;
        };
        return custom;
    };
    MLSampleApplyTheme(self.param, self.traitCollection);
    self.stream = [[MarklineStream alloc] initWithParam:self.param renderObjectReuseEnabled:self.reuseSwitch.isOn schedulingPolicy:MarklineStreamSchedulingPolicyAdaptive preparesPlayback:YES];

    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:self.param];
    [self.marklineView releaseContent];
    [self.marklineView removeFromSuperview];
    self.marklineView = [[MarklinePlaybackView alloc] initWithFrame:CGRectZero];
    [self.marklineView bindDocument:document];
    self.marklineView.playbackEnabled = self.playbackSwitch.isOn;
    __weak MarklineStream *sourceStream = self.stream;
    self.marklineView.buildDemandHandler = ^(BOOL needed) { [sourceStream setBuildDemand:needed]; };
    [self.marklineView showAll];
    [self playbackSpeedChanged];
    __weak typeof(self) weakSelf = self;
    self.marklineView.playbackChangeHandler = ^(BOOL playing, CGFloat height) {
        (void)playing;
        (void)height;
        [weakSelf updatePlaybackStatus];
        [weakSelf.view setNeedsLayout];
    };
    self.marklineView.playbackCompletionHandler = ^{ [weakSelf updatePlaybackStatus]; };
    [self.scrollView addSubview:self.marklineView];
    self.profileLabel.text = @"等待开始";
    [self updatePlaybackStatus];
    [self.view setNeedsLayout];
    [self.view layoutIfNeeded];
    UIEdgeInsets insets = self.scrollView.adjustedContentInset;
    [self.scrollView setContentOffset:CGPointMake(-insets.left, -insets.top) animated:NO];
    self.followingLatestContent = YES;
}

- (void)playbackModeChanged {
    self.marklineView.playbackEnabled = self.playbackSwitch.isOn;
    __weak MarklineStream *sourceStream = self.stream;
    self.marklineView.buildDemandHandler = ^(BOOL needed) { [sourceStream setBuildDemand:needed]; };
    [self updatePlaybackStatus];
}

- (void)playbackSpeedChanged {
    self.marklineView.playbackRate = self.speedControl.selectedSegmentIndex == 0 ? 30.0 : self.speedControl.selectedSegmentIndex == 2 ? 180.0 : 60.0;
}

- (void)togglePlaybackPause {
    self.marklineView.playbackPaused = !self.marklineView.playbackPaused;
    [self updatePlaybackStatus];
}

- (void)showAllPlayback {
    [self.marklineView showAll];
    [self updatePlaybackStatus];
}

- (void)updatePlaybackStatus {
    NSString *receiving = self.receivedFinal ? @"接收完成" : self.timer ? @"接收中" : @"接收暂停";
    NSString *playing = !self.playbackSwitch.isOn ? @"即时显示" : self.marklineView.isPlaying ? (self.marklineView.playbackPaused ? @"播放暂停" : @"播放中") : self.receivedFinal ? @"播放完成" : @"等待数据";
    self.playbackStatus.text = [NSString stringWithFormat:@"%@ %lu/%lu · %@", receiving, (unsigned long)self.nextChunkIndex, (unsigned long)self.chunks.count, playing];
    [self.playbackPauseButton setTitle:self.marklineView.playbackPaused ? @"继续播放" : @"暂停播放" forState:UIControlStateNormal];
    self.playbackPauseButton.enabled = self.playbackSwitch.isOn;
}

- (void)appendNextChunk {
    if (self.awaitingUpdate) return;
    self.awaitingUpdate = YES;
    MarklineStream *stream = self.stream;
    if (self.nextChunkIndex >= self.chunks.count) {
        [self pauseStreaming];
        __weak typeof(self) weakSelf = self;
        [stream finishWithCompletion:^(MarklineStreamUpdate *update) { [weakSelf consumeUpdate:update fromStream:stream]; }];
        return;
    }
    NSString *chunk = self.chunks[self.nextChunkIndex++];
    __weak typeof(self) weakSelf = self;
    [stream appendChunk:chunk completion:^(MarklineStreamUpdate *update) { [weakSelf consumeUpdate:update fromStream:stream]; }];
}

- (void)traitCollectionDidChange:(UITraitCollection *)previous {
    [super traitCollectionDidChange:previous];
    if (!previous || ![self.traitCollection hasDifferentColorAppearanceComparedToTraitCollection:previous] || !self.stream) return;
    NSString *content = self.stream.content;
    BOOL finished = self.stream.closed;
    [self.stream cancel];
    MLSampleApplyTheme(self.param, self.traitCollection);
    MarklineStream *source = [[MarklineStream alloc] initWithParam:self.param renderObjectReuseEnabled:self.reuseSwitch.isOn schedulingPolicy:MarklineStreamSchedulingPolicyAdaptive preparesPlayback:YES];
    self.stream = source;
    self.awaitingUpdate = YES;
    __weak typeof(self) weakSelf = self;
    [source replaceContent:content completion:^(MarklineStreamUpdate *update) {
        MLPerformanceViewController *owner = weakSelf;
        if (!owner || owner.stream != source) return;
        if (update.published) {
            [owner.marklineView bindDocument:update.document];
            [owner.marklineView showAll];
        }
        [owner consumeUpdate:update fromStream:source];
        if (finished) {
            owner.awaitingUpdate = YES;
            [source finishWithCompletion:^(MarklineStreamUpdate *final) { [weakSelf consumeUpdate:final fromStream:source]; }];
        }
    }];
}

- (void)reuseModeChanged:(UISwitch *)sender {
    (void)sender;
    const BOOL resume = self.timer != nil;
    [self resetStreaming];
    if (resume) [self startStreaming];
}

- (void)consumeUpdate:(MarklineStreamUpdate *)update fromStream:(MarklineStream *)stream {
    if (stream != self.stream) return;
    self.awaitingUpdate = NO;
    if (![self.marklineView applyStreamUpdate:update replacingContent:NO]) return;
    self.receivedFinal = update.isFinal;
    [self updatePlaybackStatus];
    MarklineStreamProfile *profile = update.profile;
    if (!profile) return;
    if (!update.isFinal) {
        ++self.profileSampleCount;
        self.accumulatedBuildDuration += profile.totalDuration;
    }
    if (self.profileSampleCount > 0) {
        self.comparisonSummaries[@(profile.renderObjectReuseEnabled)] = [NSString stringWithFormat:@"%lu samples · mean %.2f ms · sum %.1f ms%@", (unsigned long)self.profileSampleCount, self.accumulatedBuildDuration * 1000.0 / self.profileSampleCount, self.accumulatedBuildDuration * 1000.0, update.isFinal ? @" · done" : @""];
    }
    NSString *mode = [self nameForParseMode:profile.parseMode];
    NSString *fallback = profile.fallbackReason.length > 0 ? [NSString stringWithFormat:@" · %@", profile.fallbackReason] : @"";
    self.profileLabel.text = [NSString stringWithFormat:@"rev %llu · %@ · RO %@%@\n%lu / %lu bytes · AST %lu · RO %lu\ncheck %.3f · clone %.3f ms\nbuild %.2f · layout %.2f · publish %.2f ms\nenv %.3f · measure %.3f · place %.3f ms\nid %.3f · project %.3f · index %.3f ms\nparse %.2f · total %.2f ms\nON: %@\nOFF: %@", update.revision, mode, profile.renderObjectReuseEnabled ? @"ON" : @"OFF", fallback, (unsigned long)profile.parsedBytes, (unsigned long)profile.inputBytes, (unsigned long)profile.reusedASTBlockCount, (unsigned long)profile.reusedRenderObjectBlockCount, profile.reuseCheckDuration * 1000.0, profile.cloneDuration * 1000.0, profile.renderObjectBuildDuration * 1000.0, profile.measureLayoutDuration * 1000.0, profile.publicationDuration * 1000.0, profile.layoutSetupDuration * 1000.0, profile.measureDuration * 1000.0, profile.placementDuration * 1000.0, profile.nodeIdentityDuration * 1000.0, profile.fragmentProjectionDuration * 1000.0, profile.interactionIndexDuration * 1000.0, profile.parseDuration * 1000.0, profile.totalDuration * 1000.0, self.comparisonSummaries[@YES] ?: @"--", self.comparisonSummaries[@NO] ?: @"--"];
    NSDictionary<NSString *, NSNumber *> *metrics = profile.buildMetrics;
    self.profileLabel.text = [self.profileLabel.text stringByAppendingFormat:@"\nparagraph %.2f · commands %.2f · split %.2f ms\nparagraphs new %@ / reused %@\nglyphs new %@ / reused %@ · fragments %@", metrics[@"paragraphProjectionNanoseconds"].doubleValue / 1e6, metrics[@"commandBuildNanoseconds"].doubleValue / 1e6, metrics[@"blockContainerSplitNanoseconds"].doubleValue / 1e6, metrics[@"paragraphCount"] ?: @0, metrics[@"reusedParagraphCount"] ?: @0, metrics[@"glyphCount"] ?: @0, metrics[@"reusedGlyphCount"] ?: @0, metrics[@"fragmentCount"] ?: @0];
    [self.view setNeedsLayout];
}

- (CGFloat)latestContentOffsetY {
    UIEdgeInsets insets = self.scrollView.adjustedContentInset;
    return MAX(-insets.top, self.scrollView.contentSize.height - CGRectGetHeight(self.scrollView.bounds) + insets.bottom);
}

- (void)stopFollowingClock {
    [self.followDisplayLink invalidate];
    self.followDisplayLink = nil;
    self.lastFollowTick = 0;
}

- (void)scrollToLatestContent {
    if (!self.followingLatestContent || self.scrollView.dragging || self.scrollView.decelerating || !self.view.window) return;
    const CGFloat target = [self latestContentOffsetY];
    if (UIAccessibilityIsReduceMotionEnabled()) {
        [self stopFollowingClock];
        self.scrollView.contentOffset = CGPointMake(self.scrollView.contentOffset.x, target);
        return;
    }
    if (fabs(target - self.scrollView.contentOffset.y) <= 0.5 || self.followDisplayLink) return;
    __weak typeof(self) weakSelf = self;
    MLStreamScrollClock *clock = [MLStreamScrollClock new];
    clock.tick = ^(CADisplayLink *link) {
        MLPerformanceViewController *controller = weakSelf;
        if (!controller) { [link invalidate]; return; }
        NSTimeInterval elapsed = controller.lastFollowTick > 0 ? link.timestamp - controller.lastFollowTick : link.duration;
        controller.lastFollowTick = link.timestamp;
        [controller advanceFollowing:elapsed];
    };
    self.followDisplayLink = [CADisplayLink displayLinkWithTarget:clock selector:@selector(displayLinkDidFire:)];
    self.followDisplayLink.preferredFramesPerSecond = 60;
    [self.followDisplayLink addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
}

- (void)advanceFollowing:(NSTimeInterval)elapsed {
    if (!self.followingLatestContent || self.scrollView.dragging || self.scrollView.decelerating || !self.view.window) {
        [self stopFollowingClock];
        return;
    }
    if (!isfinite(elapsed) || elapsed <= 0) return;
    const CGFloat target = [self latestContentOffsetY];
    const CGFloat distance = target - self.scrollView.contentOffset.y;
    // Retarget the same clock as content grows, without restarting a scroll animation per row.
    const CGFloat next = fabs(distance) <= 0.5 || UIAccessibilityIsReduceMotionEnabled() ? target : self.scrollView.contentOffset.y + distance * (1.0 - exp(-MIN(elapsed, 0.05) * 18.0));
    self.scrollView.contentOffset = CGPointMake(self.scrollView.contentOffset.x, next);
    if (fabs(target - next) <= 0.5) {
        self.scrollView.contentOffset = CGPointMake(self.scrollView.contentOffset.x, target);
        [self stopFollowingClock];
    }
}

- (void)scrollViewWillBeginDragging:(UIScrollView *)scrollView {
    self.followingLatestContent = NO;
    [self stopFollowingClock];
}

- (void)scrollViewDidEndDragging:(UIScrollView *)scrollView willDecelerate:(BOOL)decelerate {
    if (!decelerate) [self resumeFollowingIfAtBottom];
}

- (void)scrollViewDidEndDecelerating:(UIScrollView *)scrollView {
    [self resumeFollowingIfAtBottom];
}

- (void)resumeFollowingIfAtBottom {
    self.followingLatestContent = fabs([self latestContentOffsetY] - self.scrollView.contentOffset.y) <= 32.0;
    [self scrollToLatestContent];
}

- (NSString *)nameForParseMode:(MarklineStreamParseMode)mode {
    switch (mode) {
        case MarklineStreamParseModeFull: return @"FULL";
        case MarklineStreamParseModeIncremental: return @"INCREMENTAL";
        case MarklineStreamParseModeReused: return @"REUSED";
        case MarklineStreamParseModeFullFallback: return @"FULL_FALLBACK";
    }
    return @"FULL";
}

- (NSArray<NSString *> *)chunksForSource:(NSString *)source targetLength:(NSUInteger)targetLength {
    NSMutableArray<NSString *> *chunks = [NSMutableArray array];
    NSMutableString *chunk = [NSMutableString string];
    [source enumerateSubstringsInRange:NSMakeRange(0, source.length) options:NSStringEnumerationByComposedCharacterSequences usingBlock:^(NSString *substring, NSRange substringRange, NSRange enclosingRange, BOOL *stop) {
        (void)substringRange;
        (void)enclosingRange;
        (void)stop;
        [chunk appendString:substring];
        if (chunk.length >= targetLength) {
            [chunks addObject:chunk.copy];
            [chunk setString:@""];
        }
    }];
    if (chunk.length > 0) [chunks addObject:chunk.copy];
    return chunks;
}

- (NSString *)streamingSource {
    NSString *path = [NSBundle.mainBundle pathForResource:@"markline_streaming" ofType:@"md"];
    NSError *error = nil;
    NSString *source = path ? [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:&error] : nil;
    NSAssert(source.length > 0, @"Missing streaming demo resource: %@", error);
    return source ?: @"";
}

- (void)dealloc {
    [_followDisplayLink invalidate];
    [self pauseStreaming];
    [self.stream cancel];
    [self.marklineView releaseContent];
}

@end
