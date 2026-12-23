//
//  MLTextBenchmarkViewController.mm
//  Markline
//
//  Created by tsuijunxi on 12/09/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MLTextBenchmarkViewController.h"
#import <Markline/Markline.h>
#import "MLSampleTheme.h"
#import <QuartzCore/QuartzCore.h>
#import <CommonCrypto/CommonDigest.h>
#import <os/signpost.h>
#import <mach/mach.h>
#import <YYText/YYText.h>

static NSDictionary *MLMemorySample() {
    task_vm_info_data_t info = {};
    mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
    kern_return_t status = task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&info, &count);
    return @{@"valid":@(status == KERN_SUCCESS), @"footprint":@(info.phys_footprint), @"resident":@(info.resident_size)};
}

static os_log_t MLBenchmarkLog(void) {
    static os_log_t log;
    static dispatch_once_t once;
    dispatch_once(&once, ^{ log = os_log_create("com.markline.text-benchmark", OS_LOG_CATEGORY_POINTS_OF_INTEREST); });
    return log;
}

static NSString *MLBenchmarkDigest(NSString *text) {
    NSData *data = [text dataUsingEncoding:NSUTF8StringEncoding];
    unsigned char bytes[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(data.bytes, (CC_LONG)data.length, bytes);
    NSMutableString *result = [NSMutableString stringWithCapacity:sizeof(bytes) * 2];
    for (unsigned char byte : bytes) [result appendFormat:@"%02x", byte];
    return result;
}

static NSUInteger MLBenchmarkCount(NSArray<NSString *> *arguments) {
    NSUInteger index = [arguments indexOfObject:@"--benchmark-pairs"];
    if (index == NSNotFound || index + 1 >= arguments.count) return 12;
    return MIN(100, MAX(2, [arguments[index + 1] integerValue]));
}

/// Wall-clock intervals around super's drawing only; observation runs afterwards.
/// No forced display, bitmap renderer, private class hooks or GPU fences are used.
@interface MLBenchmarkDrawRecorder : NSObject
@property (nonatomic, copy) NSString *engine;
@property (nonatomic) NSUInteger caseIndex;
@property (nonatomic) CFTimeInterval firstBegin;
@property (nonatomic) CFTimeInterval firstEnd;
@property (nonatomic) CFTimeInterval lastEnd;
@property (nonatomic) double seconds;
@property (nonatomic) NSUInteger calls;
@property (nonatomic) CGRect viewport;
- (void)recordBegin:(CFTimeInterval)begin end:(CFTimeInterval)end;
@end

@implementation MLBenchmarkDrawRecorder
- (void)recordBegin:(CFTimeInterval)begin end:(CFTimeInterval)end {
    NSAssert(NSThread.isMainThread, @"UIKit benchmark drawing must remain on main");
    if (!self.calls) { self.firstBegin = begin; self.firstEnd = end; }
    self.lastEnd = end;
    self.seconds += end - begin;
    self.calls += 1;
}
@end

@interface MarklineView (MLBenchmarkDocumentDrawing)
- (void)paintDocumentInRect:(CGRect)rect;
@end

@interface MLBenchmarkMarklineView : MarklineView
@property (nonatomic, strong) MLBenchmarkDrawRecorder *drawRecorder;
@end

@implementation MLBenchmarkMarklineView
- (void)paintDocumentInRect:(CGRect)rect {
    MLBenchmarkDrawRecorder *recorder = self.drawRecorder;
    if (!recorder) { [super paintDocumentInRect:rect]; return; }
    os_signpost_id_t identity = os_signpost_id_generate(MLBenchmarkLog());
    os_signpost_interval_begin(MLBenchmarkLog(), identity, "VisibleCPUTextDraw", "engine=%{public}@ case=%lu", recorder.engine, (unsigned long)recorder.caseIndex);
    CFTimeInterval begin = CACurrentMediaTime();
    [super paintDocumentInRect:rect];
    CFTimeInterval end = CACurrentMediaTime();
    os_signpost_interval_end(MLBenchmarkLog(), identity, "VisibleCPUTextDraw");
    [recorder recordBegin:begin end:end];
}
@end

API_AVAILABLE(ios(15.0))
@interface MLBenchmarkTextFragment : NSTextLayoutFragment
@property (nonatomic, strong) MLBenchmarkDrawRecorder *drawRecorder;
@end

@implementation MLBenchmarkTextFragment
- (void)drawAtPoint:(CGPoint)point inContext:(CGContextRef)context {
    MLBenchmarkDrawRecorder *recorder = self.drawRecorder;
    // Exclude UIKit's offscreen paragraph prefetch from the visible-region sum.
    if (!recorder || !CGRectIntersectsRect(self.layoutFragmentFrame, recorder.viewport)) {
        [super drawAtPoint:point inContext:context];
        return;
    }
    os_signpost_id_t identity = os_signpost_id_generate(MLBenchmarkLog());
    os_signpost_interval_begin(MLBenchmarkLog(), identity, "VisibleCPUTextDraw", "engine=%{public}@ case=%lu", recorder.engine, (unsigned long)recorder.caseIndex);
    CFTimeInterval begin = CACurrentMediaTime();
    [super drawAtPoint:point inContext:context];
    CFTimeInterval end = CACurrentMediaTime();
    os_signpost_interval_end(MLBenchmarkLog(), identity, "VisibleCPUTextDraw");
    [recorder recordBegin:begin end:end];
}
@end

/// Public TextKit extension point; leaves UITextView's own viewport/rendering in place.
/// If UIKit already owns this delegate, the benchmark leaves it alone and reports null.
API_AVAILABLE(ios(15.0))
@interface MLBenchmarkFragmentDelegate : NSObject <NSTextLayoutManagerDelegate>
@property (nonatomic, strong) MLBenchmarkDrawRecorder *drawRecorder;
@end

@implementation MLBenchmarkFragmentDelegate
- (NSTextLayoutFragment *)textLayoutManager:(NSTextLayoutManager *)manager textLayoutFragmentForLocation:(id<NSTextLocation>)location inTextElement:(NSTextElement *)element {
    MLBenchmarkTextFragment *fragment = [[MLBenchmarkTextFragment alloc] initWithTextElement:element range:nil];
    fragment.drawRecorder = self.drawRecorder;
    return fragment;
}
@end

@interface MLTextBenchmarkViewController ()
@property (nonatomic, strong) UILabel *statusLabel;
@property (nonatomic, strong) UIView *viewport;
@property (nonatomic, strong) CADisplayLink *displayLink;
@property (nonatomic, strong) MLBenchmarkDrawRecorder *drawRecorder;
@property (nonatomic, strong) id fragmentDelegate;
@property (nonatomic, strong) NSMutableArray<NSDictionary *> *results;
@property (nonatomic, strong) NSMutableDictionary *currentResult;
@property (nonatomic, strong) MarklineDocument *validationDocument;
@property (nonatomic, strong) UITextView *validationTextView;
@property (nonatomic, strong) YYTextView *validationYYTextView;
@property (nonatomic, copy) NSString *runID;
@property (nonatomic, copy) NSArray<NSString *> *baseParagraphs;
@property (nonatomic, copy) NSDictionary *benchmarkFixture;
@property (nonatomic, copy) NSArray<NSString *> *pairParagraphs;
@property (nonatomic) NSUInteger caseIndex;
@property (nonatomic) NSUInteger pairCount;
@property (nonatomic, copy) NSString *memoryEngine;
@property (nonatomic, strong) NSDictionary *memoryBaseline;
@property (nonatomic, strong) NSDictionary *memoryAfterPrepare;
@property (nonatomic, strong) NSDictionary *memoryAfterDisplay;
@property (nonatomic, strong) NSDictionary *memoryAfterRelease;
@property (nonatomic, weak) UIView *memoryRenderedView;
@property (nonatomic) BOOL fontPrewarmStarted;
@property (nonatomic) BOOL fontPrewarmCompleted;
@property (nonatomic, copy) NSDictionary *fontPrewarmReport;
@property (nonatomic) BOOL started;
@property (nonatomic) BOOL canceled;
@property (nonatomic) BOOL probesEnabled;
@property (nonatomic) BOOL refreshRecorded;
@property (nonatomic) CFTimeInterval inputReadyTime;
@property (nonatomic) CFTimeInterval synchronousReadyTime;
@property (nonatomic) os_signpost_id_t refreshIdentity;
@property (nonatomic) BOOL videoMode;
@property (nonatomic, strong) UIView *videoMarker;
@property (nonatomic, strong) CALayer *videoHeartbeat;
@property (nonatomic) CFTimeInterval videoScheduledInput;
@property (nonatomic, strong) dispatch_source_t videoStartTimer;
- (void)startBenchmark;
@end

static void MLBenchmarkStart(CFNotificationCenterRef center, void *observer, CFStringRef name, const void *object, CFDictionaryRef info) {
    if (@available(iOS 16.0, *)) {
        MLTextBenchmarkViewController *controller = (__bridge MLTextBenchmarkViewController *)observer;
        dispatch_async(dispatch_get_main_queue(), ^{ [controller startBenchmark]; });
    }
}

@implementation MLTextBenchmarkViewController

- (void)viewDidLoad {
    [super viewDidLoad];
    self.title = @"Markline / UITextView / YYText";
    self.view.backgroundColor = UIColor.systemBackgroundColor;
    self.results = [NSMutableArray array];
    self.runID = NSUUID.UUID.UUIDString;
    self.pairCount = MLBenchmarkCount(NSProcessInfo.processInfo.arguments);
    if ([NSProcessInfo.processInfo.arguments containsObject:@"--benchmark-memory-markline"]) self.memoryEngine = @"Markline";
    if ([NSProcessInfo.processInfo.arguments containsObject:@"--benchmark-memory-native"]) self.memoryEngine = @"UITextView";
    NSUInteger memoryIndex = [NSProcessInfo.processInfo.arguments indexOfObject:@"--benchmark-memory-engine"];
    if (memoryIndex != NSNotFound && memoryIndex + 1 < NSProcessInfo.processInfo.arguments.count) {
        NSString *engine = NSProcessInfo.processInfo.arguments[memoryIndex + 1];
        if ([@[@"Markline", @"UITextView", @"YYTextView"] containsObject:engine]) self.memoryEngine = engine;
    }
    self.videoMode = [NSProcessInfo.processInfo.arguments containsObject:@"--benchmark-video"];
    self.probesEnabled = !self.memoryEngine.length && !self.videoMode && ![NSProcessInfo.processInfo.arguments containsObject:@"--benchmark-passive"];
    self.statusLabel = [UILabel new];
    self.statusLabel.font = [UIFont monospacedSystemFontOfSize:12 weight:UIFontWeightRegular];
    self.statusLabel.numberOfLines = 4;
    [self.view addSubview:self.statusLabel];
    if (self.videoMode) {
        self.videoMarker = [UIView new];
        self.videoMarker.backgroundColor = UIColor.redColor;
        [self.view addSubview:self.videoMarker];
        self.videoHeartbeat = [CALayer layer];
        self.videoHeartbeat.backgroundColor = UIColor.blueColor.CGColor;
        [self.view.layer addSublayer:self.videoHeartbeat];
        // Keep the simulator recorder sampling actual changing frames instead
        // of emitting a sparse variable-rate stream. Never synthesize video frames.
        CABasicAnimation *pulse = [CABasicAnimation animationWithKeyPath:@"transform.translation.x"];
        pulse.fromValue = @0; pulse.toValue = @28; pulse.duration = 0.25;
        pulse.autoreverses = YES; pulse.repeatCount = 100000;
        [self.videoHeartbeat addAnimation:pulse forKey:@"sampling-heartbeat"];
    }
    self.viewport = [UIView new];
    self.viewport.backgroundColor = UIColor.systemBackgroundColor;
    self.viewport.clipsToBounds = YES;
    [self.view addSubview:self.viewport];
    [MarklineEngine registerFont:@"PingFangSC" regularName:@"PingFangSC-Regular" semiBoldName:@"PingFangSC-Semibold" boldName:@"PingFangSC-Bold"];
    NSString *seed = @"长文阅读需要稳定的文字布局。我们用同一段中英文正文比较两种排版方式，确保字体、字号、内容宽度和段落间距保持一致。每次都创建新的文档和视图，完成整篇文字的换行与高度计算，再交给系统正常绘制到屏幕。The same visible content is laid out with the same font and width. This comparison measures the complete document rather than an assignment or only the first viewport. Reliable measurements distinguish text shaping, line breaking, geometry publication and the system presentation pipeline.";
    NSMutableArray *paragraphs = [NSMutableArray array];
    NSUInteger remaining = 13574;
    while (remaining) {
        NSUInteger count = MIN(remaining, seed.length);
        [paragraphs addObject:[seed substringToIndex:count]];
        remaining -= count;
    }
    self.baseParagraphs = paragraphs;
    NSArray *arguments = NSProcessInfo.processInfo.arguments;
    NSUInteger fixtureArgument = [arguments indexOfObject:@"--benchmark-fixture"];
    if (fixtureArgument != NSNotFound && fixtureArgument + 1 < arguments.count) {
        NSURL *url = [NSBundle.mainBundle URLForResource:@"markline_text_benchmark_fixtures" withExtension:@"json"];
        NSData *data = [NSData dataWithContentsOfURL:url];
        NSDictionary *corpus = data ? [NSJSONSerialization JSONObjectWithData:data options:0 error:nil] : nil;
        for (NSDictionary *fixture in corpus[@"batches"]) {
            if ([fixture[@"id"] isEqualToString:arguments[fixtureArgument + 1]]) {
                self.benchmarkFixture = fixture;
                self.baseParagraphs = fixture[@"paragraphs"];
                break;
            }
        }
        NSAssert(self.benchmarkFixture, @"Unknown or missing benchmark fixture");
    }
}

- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    CGFloat top = self.view.safeAreaInsets.top;
    self.statusLabel.frame = CGRectMake(16, top + 4, self.view.bounds.size.width - 32, 76);
    if (self.videoMode) {
        self.videoMarker.frame = CGRectMake(16, top + 4, 40, 24);
        self.videoHeartbeat.frame = CGRectMake(16, top + 36, 8, 8);
        self.statusLabel.frame = CGRectMake(64, top + 4, self.view.bounds.size.width - 80, 76);
    }
    self.viewport.frame = CGRectMake(16, top + 88, self.view.bounds.size.width - 32, MAX(1, self.view.bounds.size.height - top - 88 - self.view.safeAreaInsets.bottom));
}

- (void)viewDidAppear:(BOOL)animated {
    [super viewDidAppear:animated];
    if (self.started) return;
    if ([NSProcessInfo.processInfo.arguments containsObject:@"--benchmark-wait"]) {
        self.statusLabel.text = @"等待采集信号\n不把刷新回调计为实际上屏";
        CFNotificationCenterAddObserver(CFNotificationCenterGetDarwinNotifyCenter(), (__bridge void *)self, MLBenchmarkStart,
            CFSTR("com.markline.start-text-benchmark"), nullptr, CFNotificationSuspensionBehaviorDeliverImmediately);
    } else {
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC), dispatch_get_main_queue(), ^{ [self startBenchmark]; });
    }
}

- (void)viewDidDisappear:(BOOL)animated {
    [super viewDidDisappear:animated];
    self.canceled = YES;
    if (self.videoStartTimer) { dispatch_source_cancel(self.videoStartTimer); self.videoStartTimer = nil; }
    [self.displayLink invalidate];
    self.displayLink = nil;
    if (self.currentResult && self.refreshIdentity != OS_SIGNPOST_ID_INVALID && !self.refreshRecorded) {
        os_signpost_interval_end(MLBenchmarkLog(), self.refreshIdentity, "ReadyInputToRefreshProxy", "canceled");
    }
    CFNotificationCenterRemoveEveryObserver(CFNotificationCenterGetDarwinNotifyCenter(), (__bridge void *)self);
}

- (void)startBenchmark {
    if (self.started || self.canceled || !self.view.window) return;
    if ([NSProcessInfo.processInfo.arguments containsObject:@"--benchmark-font-prewarm"] && !self.fontPrewarmCompleted) {
        if (self.fontPrewarmStarted) return;
        self.fontPrewarmStarted = YES;
        NSDictionary *before = MLMemorySample();
        CFTimeInterval begin = CACurrentMediaTime();
        MarklineParam *warm = [MarklineParam new];
        warm.content = @"Aa中文あ한😀"; // Representative scripts, never the measured article.
        warm.fontName = @"PingFangSC";
        warm.fontSize = 14;
        __weak __typeof__(self) weakSelf = self;
        [MarklineEngine prewarmFontsWithParam:warm completion:^(BOOL ready) {
            __strong __typeof__(weakSelf) self = weakSelf;
            if (!self || self.canceled) return;
            self.fontPrewarmReport = @{@"enabled":@YES, @"ready":@(ready),
                @"elapsedMs":@((CACurrentMediaTime() - begin) * 1000),
                @"before":before, @"after":MLMemorySample(), @"sample":@"Aa中文あ한😀",
                @"scope":@"Font resolution/export/fingerprint only; no measured-article shaping or layout"};
            self.fontPrewarmCompleted = YES;
            [self startBenchmark];
        }];
        return;
    }
    self.started = YES;
    self.displayLink = [CADisplayLink displayLinkWithTarget:self selector:@selector(displayTick:)];
    [self.displayLink addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
    [self runNextCase];
}

- (NSArray<NSString *> *)paragraphsForPair:(NSUInteger)pair {
    if (self.benchmarkFixture || [NSProcessInfo.processInfo.arguments containsObject:@"--benchmark-repeat-content"]) return self.baseParagraphs;
    NSMutableArray *paragraphs = [NSMutableArray array];
    static NSRegularExpression *latinRuns;
    static dispatch_once_t once;
    dispatch_once(&once, ^{ latinRuns = [NSRegularExpression regularExpressionWithPattern:@"[A-Za-z]{3,}(?: +[A-Za-z]+)*" options:0 error:nil]; });
    [self.baseParagraphs enumerateObjectsUsingBlock:^(NSString *paragraph, NSUInteger index, BOOL *stop) {
        NSUInteger code = 1 + pair * self.baseParagraphs.count + index;
        NSString *stamp = [NSString stringWithFormat:@"%c%c%c", (int)('a' + code / 676 % 26), (int)('a' + code / 26 % 26), (int)('a' + code % 26)];
        NSMutableString *changed = [paragraph mutableCopy];
        for (NSTextCheckingResult *match in [latinRuns matchesInString:paragraph options:0 range:NSMakeRange(0, paragraph.length)].reverseObjectEnumerator) {
            [changed replaceCharactersInRange:NSMakeRange(match.range.location, 3) withString:stamp];
        }
        [paragraphs addObject:changed];
    }];
    return paragraphs;
}

/// All six permutations balance predecessor and position over six rounds.
- (NSArray<NSString *> *)enginesForRound:(NSUInteger)round {
    if ([NSProcessInfo.processInfo.arguments containsObject:@"--benchmark-textkit-only"]) {
        BOOL nativeFirst = [NSProcessInfo.processInfo.arguments containsObject:@"--benchmark-native-first"];
        return ((round % 2 == 0) == nativeFirst) ? @[@"UITextView", @"Markline"] : @[@"Markline", @"UITextView"];
    }
    NSArray *orders = @[@[@"Markline", @"UITextView", @"YYTextView"],
        @[@"UITextView", @"YYTextView", @"Markline"], @[@"YYTextView", @"Markline", @"UITextView"],
        @[@"YYTextView", @"UITextView", @"Markline"], @[@"Markline", @"YYTextView", @"UITextView"],
        @[@"UITextView", @"Markline", @"YYTextView"]];
    NSUInteger offset = [NSProcessInfo.processInfo.arguments containsObject:@"--benchmark-native-first"] ? 3 : 0;
    return orders[(round + offset) % orders.count];
}

- (void)runNextCase {
    if (self.canceled) return;
    if (self.caseIndex == (self.memoryEngine.length ? 1 : self.pairCount * [self enginesForRound:0].count)) {
        [self.displayLink invalidate]; self.displayLink = nil;
        self.statusLabel.text = @"完成：全文准备 / 可见 CPU 绘制 / 首屏刷新代理\n实际呈现和 GPU 完成：需 Instruments 验证\n结果：Documents/text-benchmark.json";
        if (self.memoryEngine.length) {
            @autoreleasepool {
                for (UIView *view in self.viewport.subviews) [view removeFromSuperview];
                self.validationDocument = nil;
                self.validationTextView = nil;
                self.validationYYTextView = nil;
                self.fragmentDelegate = nil;
                self.drawRecorder = nil;
            }
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
                self.memoryAfterRelease = MLMemorySample();
                [self saveResults:YES];
            });
        } else [self saveResults:YES];
        return;
    }
    for (UIView *view in self.viewport.subviews) [view removeFromSuperview];
    self.fragmentDelegate = nil;
    self.validationDocument = nil;
    self.validationTextView = nil;
    self.validationYYTextView = nil;
    NSUInteger engineCount = [self enginesForRound:0].count;
    NSUInteger pair = self.caseIndex / engineCount;
    if (!(self.caseIndex % engineCount)) self.pairParagraphs = [self paragraphsForPair:pair];
    NSString *engine = self.memoryEngine ?: [self enginesForRound:pair][self.caseIndex % engineCount];
    BOOL attributedInput = ![engine isEqualToString:@"Markline"];
    self.statusLabel.text = [NSString stringWithFormat:@"%@ · %lu/%lu\n全文准备与绘制分开统计\n刷新代理 ≠ 实际上屏", engine, (unsigned long)(pair + 1), (unsigned long)self.pairCount];
    CGFloat width = self.viewport.bounds.size.width;
    // Both inputs are ready before the three measured scopes start. Markdown
    // parsing remains included for Markline; native receives attributed text.
    // Same boundary for both engines: source paragraphs exist, case input/view/document do not.
    if (self.memoryEngine.length) self.memoryBaseline = MLMemorySample();
    MarklineParam *param = nil;
    NSAttributedString *text = nil;
    if (attributedInput) {
        NSMutableParagraphStyle *style = [NSMutableParagraphStyle new];
        style.minimumLineHeight = 21; style.maximumLineHeight = 21;
        style.paragraphSpacing = 11.7;
        style.alignment = NSTextAlignmentNatural;
        text = [[NSAttributedString alloc] initWithString:[self.pairParagraphs componentsJoinedByString:@"\n"] attributes:@{
            NSFontAttributeName:[UIFont fontWithName:@"PingFangSC-Regular" size:14], NSParagraphStyleAttributeName:style, NSForegroundColorAttributeName:[UIColor.labelColor resolvedColorWithTraitCollection:self.traitCollection]}];
    } else {
        param = [MarklineParam new];
        NSString *source = [self.pairParagraphs componentsJoinedByString:@"\n\n"];
        // Prose fixtures describe literal entity spellings; preserve those
        // characters through Markdown decoding. Input preparation is untimed.
        param.content = self.benchmarkFixture ? [source stringByReplacingOccurrencesOfString:@"&" withString:@"&amp;"] : source;
        param.maxWidth = width; param.fontName = @"PingFangSC"; param.fontSize = 14;
        param.lineSpace = 0.5; param.align = MarklineAlignNatural;
        param.enableSemanticContentRightToLeft = NO;
        MLSampleApplyTheme(param, self.traitCollection);
    }
    if (self.videoMode) {
        // Commit the empty viewport and an independently animated marker at
        // least500ms before the load. Setting a UIView color immediately before
        // synchronous work would incorrectly make marker and text appear together.
        [self.videoMarker.layer removeAllAnimations];
        self.videoMarker.backgroundColor = UIColor.greenColor;
        CFTimeInterval markerStart = CACurrentMediaTime() + 0.5;
        self.videoScheduledInput = markerStart + 0.001;
        CABasicAnimation *signal = [CABasicAnimation animationWithKeyPath:@"backgroundColor"];
        signal.fromValue = (__bridge id)UIColor.redColor.CGColor;
        signal.toValue = (__bridge id)UIColor.greenColor.CGColor;
        signal.beginTime = [self.videoMarker.layer convertTime:markerStart fromLayer:nil];
        signal.duration = 0.001;
        signal.fillMode = kCAFillModeBoth;
        signal.removedOnCompletion = NO;
        [self.videoMarker.layer addAnimation:signal forKey:@"video-start"];
        // dispatch_after may coalesce a500ms timer by tens of milliseconds.
        // Audit lateness below and use a zero-leeway timer for the video anchor.
        self.videoStartTimer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, DISPATCH_TIMER_STRICT, dispatch_get_main_queue());
        dispatch_source_set_timer(self.videoStartTimer, dispatch_time(DISPATCH_TIME_NOW, (int64_t)((self.videoScheduledInput - CACurrentMediaTime()) * NSEC_PER_SEC)), DISPATCH_TIME_FOREVER, 0);
        dispatch_source_set_event_handler(self.videoStartTimer, ^{
            dispatch_source_cancel(self.videoStartTimer);
            self.videoStartTimer = nil;
            if (!self.canceled) [self loadCaseWithParam:param attributedText:text engine:engine];
        });
        dispatch_resume(self.videoStartTimer);
        return;
    }
    [self loadCaseWithParam:param attributedText:text engine:engine];
}

- (void)refreshThemeInView:(UIView *)view {
    if ([view isKindOfClass:MarklineView.class]) {
        MarklineParam *param = [self.validationDocument.param copy];
        if (param) {
            MLSampleApplyTheme(param, self.traitCollection);
            [(MarklineView *)view updateAppearanceWithParam:param completion:nil];
        }
        return;
    }
    if ([view isKindOfClass:UITextView.class] || [view isKindOfClass:YYTextView.class]) {
        NSAttributedString *original = [(id)view attributedText];
        if (original.length) {
            NSMutableAttributedString *text = [original mutableCopy];
            [text addAttribute:NSForegroundColorAttributeName value:[UIColor.labelColor resolvedColorWithTraitCollection:self.traitCollection] range:NSMakeRange(0, text.length)];
            [(id)view setAttributedText:text];
        }
        return;
    }
    for (UIView *child in view.subviews) [self refreshThemeInView:child];
}

- (void)traitCollectionDidChange:(UITraitCollection *)previous {
    [super traitCollectionDidChange:previous];
    if (!previous || ![self.traitCollection hasDifferentColorAppearanceComparedToTraitCollection:previous]) return;
    // A theme change introduces extra work; do not count this case as a clean measurement.
    self.currentResult[@"themeChanged"] = @YES;
    self.currentResult[@"valid"] = @NO;
    [self refreshThemeInView:self.viewport];
}

- (void)loadCaseWithParam:(MarklineParam *)param attributedText:(NSAttributedString *)text engine:(NSString *)engine {
    BOOL native = [engine isEqualToString:@"UITextView"];
    CGFloat width = self.viewport.bounds.size.width;
    NSUInteger pair = self.caseIndex / [self enginesForRound:0].count;
    self.drawRecorder = [MLBenchmarkDrawRecorder new];
    self.drawRecorder.engine = engine;
    self.drawRecorder.caseIndex = self.caseIndex;
    self.drawRecorder.viewport = self.viewport.bounds;
    self.currentResult = [@{@"engine":engine, @"caseIndex":@(self.caseIndex), @"pair":@(pair), @"warmup":@(pair == 0),
        @"inputDigest":MLBenchmarkDigest([self.pairParagraphs componentsJoinedByString:@""])} mutableCopy];
    if (self.benchmarkFixture) {
        self.currentResult[@"fixtureID"] = self.benchmarkFixture[@"id"];
        self.currentResult[@"firstExposure"] = @(pair == 0);
        self.currentResult[@"visibleTextUTF16Units"] = @([self.pairParagraphs componentsJoinedByString:@""].length);
    }
    self.refreshRecorded = NO;
    self.refreshIdentity = os_signpost_id_generate(MLBenchmarkLog());
    os_signpost_interval_begin(MLBenchmarkLog(), self.refreshIdentity, "ReadyInputToRefreshProxy", "engine=%{public}@ case=%lu", engine, (unsigned long)self.caseIndex);
    self.inputReadyTime = CACurrentMediaTime();
    if (self.videoMode) self.currentResult[@"inputSchedulingDelayMs"] = @((self.inputReadyTime - self.videoScheduledInput) * 1000);
    UIView *displayView = nil;
    CGFloat height = 0;
    CFTimeInterval creationSeconds = 0, preparationSeconds = 0;
    os_signpost_id_t prepareID = os_signpost_id_generate(MLBenchmarkLog());
    if (native) {
        CFTimeInterval creationStart = CACurrentMediaTime();
        UITextView *view = [UITextView textViewUsingTextLayoutManager:YES];
        view.frame = self.viewport.bounds;
        view.editable = NO; view.selectable = YES; view.dataDetectorTypes = UIDataDetectorTypeNone;
        view.backgroundColor = UIColor.systemBackgroundColor;
        view.textContainerInset = UIEdgeInsetsZero;
        view.textContainer.lineFragmentPadding = 0;
        view.textContainer.widthTracksTextView = NO;
        view.textContainer.size = CGSizeMake(width, CGFLOAT_MAX);
        view.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
        if (self.probesEnabled && !view.textLayoutManager.delegate) {
            MLBenchmarkFragmentDelegate *delegate = [MLBenchmarkFragmentDelegate new];
            delegate.drawRecorder = self.drawRecorder;
            self.fragmentDelegate = delegate;
            view.textLayoutManager.delegate = delegate;
            self.currentResult[@"drawProbe"] = @"public-NSTextLayoutFragment-subclass";
        } else {
            self.currentResult[@"drawProbe"] = self.probesEnabled ? @"unavailable-existing-delegate" : @"disabled-control";
        }
        creationSeconds = CACurrentMediaTime() - creationStart;
        os_signpost_interval_begin(MLBenchmarkLog(), prepareID, "FullDocumentPreparation", "engine=%{public}@ case=%lu", engine, (unsigned long)self.caseIndex);
        CFTimeInterval start = CACurrentMediaTime();
        view.attributedText = text;
        NSTextLayoutManager *manager = view.textLayoutManager;
        if (!self.videoMode || [NSProcessInfo.processInfo.arguments containsObject:@"--benchmark-force-full-layout"]) {
            [manager ensureLayoutForRange:manager.textContentManager.documentRange];
        }
        height = CGRectGetMaxY(manager.usageBoundsForTextContainer);
        [view layoutIfNeeded];
        preparationSeconds = CACurrentMediaTime() - start;
        os_signpost_interval_end(MLBenchmarkLog(), prepareID, "FullDocumentPreparation");
        self.validationTextView = view;
        self.currentResult[@"valid"] = @(manager != nil && (!self.videoMode ? height > 0 : text.length > 0));
        displayView = view;
    } else if ([engine isEqualToString:@"YYTextView"]) {
        CFTimeInterval creationStart = CACurrentMediaTime();
        YYTextView *view = [[YYTextView alloc] initWithFrame:self.viewport.bounds];
        view.editable = NO; view.selectable = YES;
        view.dataDetectorTypes = UIDataDetectorTypeNone;
        view.textParser = nil;
        view.backgroundColor = UIColor.systemBackgroundColor;
        view.textContainerInset = UIEdgeInsetsZero;
        view.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
        creationSeconds = CACurrentMediaTime() - creationStart;
        os_signpost_interval_begin(MLBenchmarkLog(), prepareID, "FullDocumentPreparation", "engine=%{public}@ case=%lu", engine, (unsigned long)self.caseIndex);
        CFTimeInterval start = CACurrentMediaTime();
        view.attributedText = text;
        // In YYText1.0.7 this public getter flushes deferred full-document layout.
        // YYTextView appends an internal caret CR: do not count that as input.
        YYTextLayout *layout = view.textLayout;
        height = layout.textBoundingSize.height;
        [view layoutIfNeeded];
        preparationSeconds = CACurrentMediaTime() - start;
        os_signpost_interval_end(MLBenchmarkLog(), prepareID, "FullDocumentPreparation");
        self.validationYYTextView = view;
        self.currentResult[@"valid"] = @(layout != nil && height > 0 && layout.visibleRange.location == 0 && NSMaxRange(layout.visibleRange) >= text.length);
        self.currentResult[@"laidOutUTF16Units"] = @(MIN(NSMaxRange(layout.visibleRange), text.length));
        self.currentResult[@"inputUTF16UnitsIncludingSeparators"] = @(text.length);
        self.currentResult[@"drawProbe"] = @"unavailable-no-public-YYTextView-draw-hook";
        displayView = view;
    } else {
        os_signpost_interval_begin(MLBenchmarkLog(), prepareID, "FullDocumentPreparation", "engine=%{public}@ case=%lu", engine, (unsigned long)self.caseIndex);
        CFTimeInterval start = CACurrentMediaTime();
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
        preparationSeconds = CACurrentMediaTime() - start;
        os_signpost_interval_end(MLBenchmarkLog(), prepareID, "FullDocumentPreparation");
        height = document.height;
        self.validationDocument = document;
        self.currentResult[@"valid"] = @(document != nil && height > 0);
        CFTimeInterval creationStart = CACurrentMediaTime();
        UIScrollView *scroll = [[UIScrollView alloc] initWithFrame:self.viewport.bounds];
        scroll.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
        MarklineView *body = self.probesEnabled ? [[MLBenchmarkMarklineView alloc] initWithDocument:document] : [[MarklineView alloc] initWithDocument:document];
        if (self.probesEnabled) ((MLBenchmarkMarklineView *)body).drawRecorder = self.drawRecorder;
        body.frame = CGRectMake(0, 0, width, height);
        [scroll addSubview:body]; scroll.contentSize = body.bounds.size;
        creationSeconds = CACurrentMediaTime() - creationStart;
        self.currentResult[@"drawProbe"] = self.probesEnabled ? @"Markline-document-drawing-callback" : @"disabled-control";
        displayView = scroll;
    }
    if (self.memoryEngine.length) {
        self.memoryAfterPrepare = MLMemorySample();
        self.memoryRenderedView = displayView;
    }
    CFTimeInterval mountStart = CACurrentMediaTime();
    [self.viewport addSubview:displayView];
    [displayView layoutIfNeeded];
    self.synchronousReadyTime = CACurrentMediaTime();
    BOOL fullDocument = !native || !self.videoMode || [NSProcessInfo.processInfo.arguments containsObject:@"--benchmark-force-full-layout"];
    self.currentResult[@"fullPreparationMs"] = fullDocument ? @(preparationSeconds * 1000) : NSNull.null;
    self.currentResult[@"synchronousPreparationMs"] = @(preparationSeconds * 1000);
    self.currentResult[@"fullDocumentLayoutForced"] = @(fullDocument);
    self.currentResult[@"viewCreationMs"] = @(creationSeconds * 1000);
    self.currentResult[@"viewMountMs"] = @((self.synchronousReadyTime - mountStart) * 1000);
    self.currentResult[@"readyForDrawingMs"] = @((self.synchronousReadyTime - self.inputReadyTime) * 1000);
    self.currentResult[@"height"] = @(height);
    os_signpost_event_emit(MLBenchmarkLog(), self.refreshIdentity, "RenderReady", "engine=%{public}@ case=%lu", engine, (unsigned long)self.caseIndex);
}

- (void)displayTick:(CADisplayLink *)link {
    if (!self.currentResult || self.canceled) return;
    CFTimeInterval now = CACurrentMediaTime();
    MLBenchmarkDrawRecorder *draw = self.drawRecorder;
    if (!self.refreshRecorded && draw.calls && link.timestamp >= draw.lastEnd) {
        self.refreshRecorded = YES;
        self.currentResult[@"firstRefreshAfterDrawMs"] = @((link.timestamp - self.inputReadyTime) * 1000);
        self.currentResult[@"refreshObservedAtMs"] = @((now - self.inputReadyTime) * 1000);
        os_signpost_interval_end(MLBenchmarkLog(), self.refreshIdentity, "ReadyInputToRefreshProxy", "engine=%{public}@ case=%lu proxy-only", draw.engine, (unsigned long)self.caseIndex);
    }
    // Observe the initial display window, not arbitrary later redraws. Require
    // two refresh intervals with no draw activity and at least100ms after mount.
    BOOL settled = draw.calls && self.refreshRecorded && now - draw.lastEnd >= 2 * (link.targetTimestamp - link.timestamp) && now - self.synchronousReadyTime >= 0.1;
    BOOL timedOut = now - self.synchronousReadyTime >= (self.videoMode ? 0.5 : (self.probesEnabled ? 1.0 : 0.15));
    if (self.memoryEngine.length && now - self.synchronousReadyTime < 2.0) return;
    if (!settled && !timedOut) return;
    if (!self.refreshRecorded) os_signpost_interval_end(MLBenchmarkLog(), self.refreshIdentity, "ReadyInputToRefreshProxy", "no-observable-draw");
    self.currentResult[@"visibleDrawing"] = @{
        @"status":draw.calls ? @"observed" : @"unavailable", @"cpuWallMs":draw.calls ? @(draw.seconds * 1000) : NSNull.null,
        @"calls":@(draw.calls), @"firstBeginMs":draw.calls ? @((draw.firstBegin - self.inputReadyTime) * 1000) : NSNull.null,
        @"lastEndMs":draw.calls ? @((draw.lastEnd - self.inputReadyTime) * 1000) : NSNull.null,
        @"settled":@(settled), @"observationWindowMs":@((now - self.synchronousReadyTime) * 1000)};
    self.currentResult[@"firstScreen"] = @{
        @"status":self.refreshRecorded ? @"refresh-proxy-only" : @"unavailable", @"actualPresentedMs":NSNull.null, @"gpuCompletionMs":NSNull.null,
        @"firstRefreshAfterDrawMs":self.currentResult[@"firstRefreshAfterDrawMs"] ?: NSNull.null};
    // Delay correctness reads/hashing and JSON writes until after the display
    // observation window, so validation cannot delay the first draw/refresh.
    if (self.memoryEngine.length) {
        self.memoryAfterDisplay = MLMemorySample();
        self.currentResult[@"memoryWindowAttached"] = @(self.memoryRenderedView.window != nil);
    }
    NSString *nativeText = self.validationYYTextView ? self.validationYYTextView.text : self.validationTextView.text;
    NSString *rawText = self.validationDocument ? self.validationDocument.rawContent : [nativeText stringByReplacingOccurrencesOfString:@"\n" withString:@""];
    self.currentResult[@"renderedTextDigest"] = MLBenchmarkDigest(rawText ?: @"");
    if (self.benchmarkFixture && ![self.currentResult[@"renderedTextDigest"] isEqual:self.currentResult[@"inputDigest"]]) {
        self.currentResult[@"mismatchedRenderedText"] = rawText ?: @"";
    }
    [self.results addObject:self.currentResult];
    self.currentResult = nil;
    [self saveResults:NO];
    self.caseIndex += 1;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.15 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{ [self runNextCase]; });
}

- (void)saveResults:(BOOL)complete {
    NSDictionary *report = @{
        @"schemaVersion":@3, @"runID":self.runID, @"complete":@(complete), @"rounds":self.results,
        @"fontPrewarm":self.fontPrewarmReport ?: @{@"enabled":@NO},
        @"memoryComparison":@{
            @"engine":self.memoryEngine ?: @"",
            @"baselineBeforeCaseInputs":self.memoryBaseline ?: NSNull.null,
            @"afterViewCreationAndFullLayout":self.memoryAfterPrepare ?: NSNull.null,
            @"afterTwoSecondsOnscreen":self.memoryAfterDisplay ?: NSNull.null,
            @"afterTwoSecondsReleased":self.memoryAfterRelease ?: NSNull.null,
            @"viewReleased":@(self.memoryRenderedView == nil),
            @"metric":@"TASK_VM_INFO.phys_footprint; process-wide, settled, not peak or exclusive allocations; input creation included in increment"},
        @"conditions":@{@"configuration":
#if DEBUG
            @"Debug",
#else
            @"Release",
#endif
            @"osVersion":UIDevice.currentDevice.systemVersion, @"width":@(self.viewport.bounds.size.width), @"viewportHeight":@(self.viewport.bounds.size.height),
            @"font":@"PingFangSC-Regular", @"fontSize":@14, @"lineHeight":@21, @"paragraphSpacing":@11.7,
            @"fixtureID":self.benchmarkFixture[@"id"] ?: @"legacy-repeated-seed", @"visibleTextUTF16UnitsExcludingSeparators":@([self.baseParagraphs componentsJoinedByString:@""].length), @"paragraphs":@(self.baseParagraphs.count), @"pairs":@(self.pairCount), @"engines":[self enginesForRound:0], @"YYTextVersion":@"1.0.7",
            @"mode":self.benchmarkFixture ? @"unique-prose-fixture-repeated-across-rounds" : [NSProcessInfo.processInfo.arguments containsObject:@"--benchmark-repeat-content"] ? @"repeated-content" : @"changed-Latin-tags-with-reusable-substrings",
            @"clock":@"CACurrentMediaTime wall clock", @"thread":@"main", @"drawProbesEnabled":@(self.probesEnabled),
            @"rendering":@"normal onscreen UIKit views; no forced display or bitmap renderer",
            @"videoMode":@(self.videoMode),
            @"videoSamplingHeartbeat":@(self.videoMode),
            @"markerRectInWindow":NSStringFromCGRect([self.videoMarker convertRect:self.videoMarker.bounds toView:self.view.window]),
            @"viewportRectInWindow":NSStringFromCGRect([self.viewport convertRect:self.viewport.bounds toView:self.view.window]),
            @"windowSize":NSStringFromCGSize(self.view.window.bounds.size)},
        @"contracts":@{
            @"fullPreparation":self.videoMode ? @"Video mode uses normal first-screen behavior: native fullPreparationMs is null unless full layout is explicitly forced; synchronousPreparationMs measures assignment/viewport preparation instead. Markline uses its published full-layout document API." : @"Ready MarklineParam to published full-layout document; ready NSAttributedString assignment to TextKit2 ensureLayout(documentRange). YYTextView assigns the same attributed text, forces its public textLayout getter and verifies all input is laid out. All exclude input construction and view creation. Markline includes Markdown parsing; this is not a pure typesetter comparison.",
            @"visibleDrawing":@"Sum of observed initial visible CPU draw callbacks after mounting. Markline observes its document drawing callback; UITextView uses super NSTextLayoutFragment.draw. Callback scopes differ; values exclude GPU/composition and are not equivalent total renderer costs. YYTextView has no public draw hook and is reported unavailable, without swizzling/private hooks. Missing callbacks are null, never zero.",
            @"firstScreen":@"Actual presentation and GPU completion are unmeasured/null. CADisplayLink timestamp after observed draws is a scheduling proxy and does not prove the case's pixels were presented. Correlate signposts with Instruments frame/compositor tracks.",
            @"videoMode":@"Optional --benchmark-video commits a scheduled red-to-green Core Animation marker500ms in advance, then loads ready inputs at its scheduled green time. Disable draw probes. UITextView uses its ordinary viewport path unless --benchmark-force-full-layout is supplied. Derive marker-to-visible-text latency externally from video PTS; app clocks only audit start scheduling error. No equivalence to pure layout or physical-device presentation is claimed.",
            @"instrumentationControl":@"Run --benchmark-passive separately to measure preparation without drawing subclasses/delegate. First pair per process is excluded from steady-state summaries; no claim of OS/font/disk cold start."}};
    NSData *data = [NSJSONSerialization dataWithJSONObject:report options:NSJSONWritingPrettyPrinted error:nil];
    NSURL *directory = [NSFileManager.defaultManager URLsForDirectory:NSDocumentDirectory inDomains:NSUserDomainMask].firstObject;
    [data writeToURL:[directory URLByAppendingPathComponent:@"text-benchmark.json"] atomically:YES];
}
@end
