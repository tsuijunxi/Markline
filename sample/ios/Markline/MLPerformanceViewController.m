//
//  MLPerformanceViewController.m
//  Markline_Example
//
//  Created by tsuijunxi on 13/4/2026.
//  Copyright © 2023 tsuijunxi. All rights reserved.
//

#import "MLPerformanceViewController.h"
#import <Markline/Markline.h>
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
            badge.backgroundColor = [UIColor colorWithRed:0.87 green:0.96 blue:0.92 alpha:1.0];
            badge.layer.cornerRadius = 4.0;
            badge.layer.masksToBounds = YES;
            badge.accessibilityIdentifier = @"stream-demo-badge";
            [badge addSubview:label];
            return badge;
        };
        return custom;
    };
    self.stream = [[MarklineStream alloc] initWithParam:self.param renderObjectReuseEnabled:self.reuseSwitch.isOn];

    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:self.param];
    [self.marklineView releaseContent];
    [self.marklineView removeFromSuperview];
    self.marklineView = [[MarklinePlaybackView alloc] initWithFrame:CGRectZero];
    [self.marklineView bindDocument:document];
    self.marklineView.playbackEnabled = self.playbackSwitch.isOn;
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
    return @"# Markline 流式渲染演示\n\n"
            @"这是一份用于验证流式 Markdown 的长文档。数据按较大的 chunk 分批送入解析器，构建完成后由播放容器逐步展示。暂停播放时数据仍然可以继续接收；接收结束后，尚未展示的正文会继续播放。稳定段落会复用 **Block AST**、RenderNode 和段落排版事务，只有仍在增长的尾部需要重新解析与布局。\n\n"
            @"## 图片与原生组件\n\n"
            @"山景照片通过图片加载器异步加载，声明尺寸让加载前后的占位保持一致。\n\n"
            @"<img src=\"https://www.markdownguide.org/assets/images/san-juan-mountains.jpg\" alt=\"圣胡安山脉\" width=\"240\" height=\"160\" />\n\n"
            @"当前状态：<stream-badge>原生状态标签</stream-badge>，这个标签由 UILabel 展示，与前后文字一起参与排版和播放。\n\n"
            @"## 一、行内语法\n\n"
            @"普通文本可以和 **粗体**、*斜体*、***粗斜体***、~~删除线~~、<u>下划线</u> 以及 `inlineCode()` 混合出现。访问 [Markline 项目主页](https://example.com/markline) 可以验证链接样式和点击事件；转义字符如 \\*星号\\*、\\[方括号\\] 和竖线 \\| 应当按普通字符展示。\n\n"
            @"同一个段落继续加入中文、English words、数字 1234567890 和 emoji 😀🎉✅。这些内容会经过字体回退、分词、换行和字形排版，但最终仍应共享同一条跨平台渲染链路。第一行末尾使用两个空格形成硬换行。  \n下一行应当从新的视觉行开始。\n\n"
            @"## 二、引用与列表\n\n"
            @"> 流式渲染不等于每次都重建整篇文档。\n"
            @"> 稳定前缀可以复用，变化尾部重新计算，最终通过一次原子 publication 对外可见。\n\n"
            @"### 无序列表\n\n"
            @"- 解析阶段识别稳定块和可变尾部\n"
            @"- 布局阶段复用已经完成的 RenderNode\n"
            @"  - 嵌套项目继续保留正确缩进\n"
            @"  - 长文本换行后应与首行正文对齐\n"
            @"- 发布阶段拒绝过期 revision 覆盖新内容\n\n"
            @"### 有序列表\n\n"
            @"1. 接收新的文本 chunk\n"
            @"2. 更新累计文档并解析变化范围\n"
            @"3. 执行排版并生成 RenderPlan\n"
            @"4. 在主线程提交最新快照\n\n"
            @"### 任务列表\n\n"
            @"- [x] 保留全量解析入口\n"
            @"- [x] 支持稳定 Block AST 复用\n"
            @"- [x] 支持 RenderNode 复用\n"
            @"- [ ] 继续记录真实性能数据\n\n"
            @"## 三、阶段数据表\n\n"
            @"| 阶段 | 输入 | 主要工作 | 预期结果 |\n"
            @"| :--- | :--- | :--- | ---: |\n"
            @"| Parse | 累计 Markdown | 解析可变尾部 | AST 快照 |\n"
            @"| Build | SpecNode 树 | 创建或复用节点 | RenderNode 树 |\n"
            @"| Layout | 字体与宽度约束 | 分词、整形、换行 | RenderPlan |\n"
            @"| Publish | 最新 revision | 原子替换旧快照 | 可交互界面 |\n"
            @"| Event | 点击与选择 | 命中测试和事件分发 | 用户反馈 |\n\n"
            @"表格在窄屏上可以横向滚动。流式数据尚未形成完整表格时，解析和构建过程也不能因为缺少表体或单元格而中断。\n\n"
            @"## 四、代码块\n\n"
            @"下面的 C++ 示例包含行号、关键字高亮、缩进和较长代码行，可用于观察代码块的横向滚动与增量更新。\n\n"
            @"```cpp\n"
            @"StreamRenderResult StreamSession::append(const std::string& chunk) {\n"
            @"    document_.append(chunk);\n"
            @"    const Revision revision = revisions_.next();\n"
            @"    ParsedDocument parsed = parser_.parseIncrementally(document_, revision);\n"
            @"    std::unique_ptr<RenderNode> root = builder_.build(parsed);\n"
            @"    RenderPlan plan = layout_.perform(std::move(root), constraints_);\n"
            @"    return publisher_.commitIfCurrent(revision, std::move(plan));\n"
            @"}\n"
            @"```\n\n"
            @"代码围栏在最后三个反引号到达前属于不完整语法；这段时间内应用仍然必须可以响应滚动和点击，已经发布的 revision 也不能被半成品覆盖。\n\n"
            @"---\n\n"
            @"## 五、持续增长的正文\n\n"
            @"流式输出最常见的形态是一段逐字增长的普通正文。为了观察换行是否稳定，这里加入一段足够长的描述：当新字符到达时，只有当前块可能改变高度，前面的标题、列表、表格和代码块都应该保持原来的几何位置。用户正在阅读或选择前文时，后台产生的新 revision 不应让内容突然回到顶部，也不应清空已有的选择状态。\n\n"
            @"第二个长段落用于验证连续发布。解析耗时、布局耗时、复用块数量和输入字节数会显示在页面顶部。随着文档增长，累计字节数持续增加，但增量解析的字节数应主要由可变尾部决定；当语法边界发生变化时，系统可以安全回退到全量解析，完成后再继续增量复用。\n\n"
            @"最后一段专门用于最终收口：所有 chunk 到达以后，流式构建结果应当与一次性全量构建得到相同的文本、尺寸、绘制命令和交互区域。暂停、继续、重置和完成操作都不应该产生崩溃、重复回调或旧内容覆盖新内容的问题。";
}

- (void)dealloc {
    [_followDisplayLink invalidate];
    [self pauseStreaming];
    [self.stream cancel];
    [self.marklineView releaseContent];
}

@end
