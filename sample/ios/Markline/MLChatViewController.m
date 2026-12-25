//
//  MLChatViewController.m
//  Markline
//
//  Created by tsuijunxi on 11/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MLChatViewController.h"
#import <Markline/Markline.h>
#import "MLSampleTheme.h"
#import <math.h>
#import <QuartzCore/QuartzCore.h>

@interface MLChatMessage : NSObject
@property (nonatomic, copy) NSString *identifier;
@property (nonatomic) BOOL assistant;
@property (nonatomic, copy) NSString *source;
@property (nonatomic, copy) NSString *status;
@property (nonatomic) NSInteger fixture;
@property (nonatomic) NSUInteger generation;
@property (nonatomic, strong) MarklineDocument *document;
@property (nonatomic, strong) MarklineStream *stream;
@property (nonatomic, copy) NSArray<NSString *> *chunks;
@property (nonatomic) NSUInteger nextChunk;
@property (nonatomic) BOOL awaiting;
@property (nonatomic) BOOL finishing;
@property (nonatomic) BOOL stopRequested;
@property (nonatomic) BOOL inputFinished;
// Only unfinished presentation retains a view; completed history remains document-backed.
@property (nonatomic, strong) MarklinePlaybackView *playback;
@property (nonatomic) CGFloat rowHeight;
- (CGFloat)displayHeight;
@end
@implementation MLChatMessage
- (CGFloat)displayHeight { return self.playback ? self.playback.displayHeight : self.document.height; }
@end

@interface MLChatCell : UITableViewCell
@property (nonatomic, strong) UIView *bubble;
@property (nonatomic, strong) UILabel *text;
@property (nonatomic, strong) UILabel *status;
@property (nonatomic, strong) UIButton *answerCopyButton;
@property (nonatomic, strong) MarklineView *markdown;
@property (nonatomic, strong) MarklinePlaybackView *playback;
@property (nonatomic, strong) MLChatMessage *message;
@property (nonatomic, strong) MarklineDocument *boundDocument;
- (void)bind:(MLChatMessage *)message delegate:(id<MarklineViewDelegate>)delegate;
@end

@implementation MLChatCell
- (instancetype)initWithStyle:(UITableViewCellStyle)style reuseIdentifier:(NSString *)identifier {
    if ((self = [super initWithStyle:style reuseIdentifier:identifier])) {
        self.selectionStyle = UITableViewCellSelectionStyleNone;
        self.backgroundColor = UIColor.clearColor;
        _bubble = [UIView new]; _bubble.layer.cornerRadius = 14;
        [self.contentView addSubview:_bubble];
        _text = [UILabel new]; _text.font = [UIFont systemFontOfSize:16]; _text.numberOfLines = 0;
        [_bubble addSubview:_text];
        _status = [UILabel new]; _status.font = [UIFont systemFontOfSize:12]; _status.textColor = UIColor.secondaryLabelColor;
        [_bubble addSubview:_status];
        _answerCopyButton = [UIButton buttonWithType:UIButtonTypeSystem];
        [_answerCopyButton setTitle:@"复制" forState:UIControlStateNormal];
        _answerCopyButton.titleLabel.font = [UIFont systemFontOfSize:12];
        [_answerCopyButton addTarget:self action:@selector(copyAnswer) forControlEvents:UIControlEventTouchUpInside];
        [_bubble addSubview:_answerCopyButton];
    }
    return self;
}
- (void)prepareForReuse {
    [super prepareForReuse];
    [self.markdown cancelSelection];
    [self.playback removeFromSuperview]; self.playback = nil;
    [self.markdown removeFromSuperview]; self.markdown = nil; self.boundDocument = nil; self.message = nil;
}
- (void)bind:(MLChatMessage *)message delegate:(id<MarklineViewDelegate>)delegate {
    BOOL changed = self.message != message;
    if (changed || !message.document) { [self.markdown removeFromSuperview]; self.markdown = nil; self.boundDocument = nil; }
    if (self.playback != message.playback) { [self.playback removeFromSuperview]; self.playback = message.playback; }
    if (self.playback) {
        [self.markdown removeFromSuperview]; self.markdown = nil; self.boundDocument = nil;
        if (self.playback.superview != self.bubble) [self.bubble addSubview:self.playback];
        self.playback.contentView.delegate = delegate;
    }
    self.message = message;
    self.bubble.backgroundColor = message.assistant ? UIColor.systemBackgroundColor : [UIColor colorWithRed:0.18 green:0.39 blue:0.83 alpha:1];
    self.status.hidden = !message.assistant; self.answerCopyButton.hidden = !message.assistant;
    self.status.text = [@"Markline · " stringByAppendingString:message.status ?: @""];
    self.text.textColor = message.assistant ? UIColor.secondaryLabelColor : UIColor.whiteColor;
    self.text.text = message.assistant ? @"正在准备回答…" : message.source;
    self.text.hidden = message.assistant && message.displayHeight > 0;
    self.markdown.hidden = message.document.height <= 0;
    self.answerCopyButton.enabled = message.document.rawContent.length > 0;
    if (message.assistant && !message.playback && message.document && (!self.markdown || self.boundDocument != message.document)) {
        if (!self.markdown) {
            self.markdown = [[MarklineView alloc] initWithDocument:message.document];
            [self.bubble addSubview:self.markdown];
        } else [self.markdown bindDocument:message.document];
        self.markdown.delegate = delegate; self.boundDocument = message.document; self.markdown.hidden = message.document.height <= 0;
    }
    [self setNeedsLayout];
}
- (void)copyAnswer { UIPasteboard.generalPasteboard.string = self.message.document.rawContent ?: self.message.source; }
- (void)layoutSubviews {
    [super layoutSubviews];
    CGFloat width = self.contentView.bounds.size.width;
    if (self.message.assistant) {
        self.bubble.frame = CGRectMake(16, 8, MAX(1, width - 32), MAX(1, self.bounds.size.height - 16));
        self.status.frame = CGRectMake(12, 8, MAX(1, width - 110), 18);
        self.answerCopyButton.frame = CGRectMake(width - 92, 1, 48, 32);
        self.text.frame = CGRectMake(12, 32, MAX(1, width - 56), 24);
        self.markdown.frame = CGRectMake(12, 32, MAX(1, width - 56), self.message.document.height);
        self.playback.frame = CGRectMake(12, 32, MAX(1, width - 56), MAX(1, self.message.displayHeight));
    } else {
        CGSize size = [self.text sizeThatFits:CGSizeMake(MAX(80, width - 104), CGFLOAT_MAX)];
        CGFloat bubbleWidth = MIN(width - 48, MAX(72, ceil(size.width) + 24));
        self.bubble.frame = CGRectMake(width - bubbleWidth - 16, 8, bubbleWidth, ceil(size.height) + 20);
        self.text.frame = CGRectMake(12, 10, bubbleWidth - 24, ceil(size.height));
    }
}
@end

@interface MLChatViewController () <UITableViewDataSource, UITableViewDelegate, UITextFieldDelegate, MarklineViewDelegate, MarklinePlaybackViewDelegate>
@property (nonatomic, strong) UITableView *table;
@property (nonatomic, strong) UIView *composer;
@property (nonatomic, strong) UITextField *input;
@property (nonatomic, strong) UIButton *send;
@property (nonatomic, strong) UIButton *stop;
@property (nonatomic, strong) UIButton *retry;
@property (nonatomic, strong) UIButton *latest;
@property (nonatomic, strong) UILabel *hint;
@property (nonatomic, strong) NSMutableArray<MLChatMessage *> *messages;
@property (nonatomic, copy) NSArray<NSDictionary *> *turns;
@property (nonatomic, copy) NSArray<NSNumber *> *chunkSizes;
@property (nonatomic, strong) MLChatMessage *active;
@property (nonatomic, strong) NSTimer *timer;
@property (nonatomic, strong) dispatch_queue_t buildQueue;
@property (nonatomic) NSUInteger epoch;
@property (nonatomic) NSUInteger sampleIndex;
@property (nonatomic) NSInteger autoRemaining;
@property (nonatomic) CGFloat documentWidth;
@property (nonatomic) CGFloat keyboardOverlap;
@property (nonatomic) BOOL following;
@property (nonatomic) BOOL refreshScheduled;
@property (nonatomic) NSTimeInterval interval;
@property (nonatomic, strong) NSTimer *followTimer;
@property (nonatomic) CFTimeInterval lastFollowTime;
@property (nonatomic) BOOL adjustingRows;
@property (nonatomic) NSUInteger pendingInsertions;
@end

@implementation MLChatViewController
- (UIButton *)button:(NSString *)title action:(SEL)action {
    UIButton *button = [UIButton buttonWithType:UIButtonTypeSystem];
    [button setTitle:title forState:UIControlStateNormal]; button.titleLabel.font = [UIFont systemFontOfSize:14];
    [button addTarget:self action:action forControlEvents:UIControlEventTouchUpInside]; return button;
}
- (void)viewDidLoad {
    [super viewDidLoad]; self.title = @"QA 聊天";
    self.view.backgroundColor = UIColor.systemGroupedBackgroundColor;
    self.messages = [NSMutableArray array]; self.following = YES;
    self.buildQueue = dispatch_queue_create("markline.chat.history", DISPATCH_QUEUE_SERIAL);
    NSURL *url = [NSBundle.mainBundle URLForResource:@"markline_chat" withExtension:@"json"];
    NSDictionary *fixture = url ? [NSJSONSerialization JSONObjectWithData:[NSData dataWithContentsOfURL:url] options:0 error:nil] : nil;
    self.turns = fixture[@"turns"] ?: @[]; self.chunkSizes = fixture[@"chunkSizes"] ?: @[@24, @80];
    self.interval = MAX(0.05, [fixture[@"intervalMillis"] doubleValue] / 1000.0);
    self.navigationItem.rightBarButtonItems = @[
        [[UIBarButtonItem alloc] initWithTitle:@"重置" style:UIBarButtonItemStylePlain target:self action:@selector(resetChat)],
        [[UIBarButtonItem alloc] initWithTitle:@"连问5轮" style:UIBarButtonItemStylePlain target:self action:@selector(runConversation)]];
    self.table = [[UITableView alloc] initWithFrame:CGRectZero style:UITableViewStylePlain];
    self.table.backgroundColor = UIColor.clearColor; self.table.separatorStyle = UITableViewCellSeparatorStyleNone;
    self.table.dataSource = self; self.table.delegate = self; self.table.estimatedRowHeight = 0;
    self.table.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
    self.table.keyboardDismissMode = UIScrollViewKeyboardDismissModeInteractive;
    [self.table registerClass:MLChatCell.class forCellReuseIdentifier:@"chat"];
    [self.view addSubview:self.table];
    self.composer = [UIView new]; self.composer.backgroundColor = UIColor.systemBackgroundColor; [self.view addSubview:self.composer];
    self.input = [UITextField new]; self.input.placeholder = @"输入问题，或直接发送示例问题";
    self.input.font = [UIFont systemFontOfSize:15]; self.input.borderStyle = UITextBorderStyleRoundedRect;
    self.input.returnKeyType = UIReturnKeySend; self.input.delegate = self;
    self.input.accessibilityIdentifier = @"chat-input"; [self.composer addSubview:self.input];
    self.send = [self button:@"发送" action:@selector(sendTapped)]; self.send.accessibilityIdentifier = @"chat-send";
    self.stop = [self button:@"停止" action:@selector(stopAnswer)];
    self.retry = [self button:@"重试" action:@selector(retryAnswer)];
    self.latest = [self button:@"回到底部" action:@selector(jumpToLatest)];
    self.hint = [UILabel new]; self.hint.font = [UIFont systemFontOfSize:11]; self.hint.textColor = UIColor.secondaryLabelColor;
    for (UIView *v in @[self.send, self.stop, self.retry, self.latest, self.hint]) [self.composer addSubview:v];
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(keyboardChanged:) name:UIKeyboardWillChangeFrameNotification object:nil];
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(stopAnswer) name:UIApplicationWillResignActiveNotification object:nil];
}
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    CGFloat width = self.view.bounds.size.width, top = self.view.safeAreaInsets.top;
    CGFloat bottom = self.keyboardOverlap > 0 ? self.keyboardOverlap : self.view.safeAreaInsets.bottom;
    CGFloat composerY = MAX(top, self.view.bounds.size.height - bottom - 94);
    self.table.frame = CGRectMake(0, top, width, MAX(0, composerY - top));
    self.composer.frame = CGRectMake(0, composerY, width, 94 + bottom);
    self.input.frame = CGRectMake(12, 10, MAX(1, width - 82), 38); self.send.frame = CGRectMake(width - 66, 10, 54, 38);
    self.stop.frame = CGRectMake(8, 52, 48, 34); self.retry.frame = CGRectMake(58, 52, 48, 34);
    self.latest.frame = CGRectMake(width - 100, 52, 92, 34); self.hint.frame = CGRectMake(112, 56, MAX(1, width - 218), 26);
    CGFloat nextWidth = MAX(80, width - 56);
    if (self.documentWidth == 0) { self.documentWidth = nextWidth; [self resetChat]; }
    else if (fabs(nextWidth - self.documentWidth) > 1) {
        [self.timer invalidate]; self.timer = nil; self.autoRemaining = 0; self.active = nil;
        self.documentWidth = nextWidth;
        for (MLChatMessage *message in self.messages) if (message.assistant) {
            if (message.stream) message.status = @"宽度变化，已停止";
            [message.stream cancel]; message.stream = nil;
            [message.playback releaseContent]; message.playback = nil; [self rebuild:message];
        } [self updateControls];
    }
}
- (void)keyboardChanged:(NSNotification *)notification {
    CGRect frame = [self.view convertRect:[notification.userInfo[UIKeyboardFrameEndUserInfoKey] CGRectValue] fromView:nil];
    self.keyboardOverlap = MAX(0, CGRectGetMaxY(self.view.bounds) - CGRectGetMinY(frame));
    [UIView animateWithDuration:0.25 animations:^{ [self.view setNeedsLayout]; [self.view layoutIfNeeded]; } completion:^(BOOL done) {
        if (self.following) [self scrollToBottom];
    }];
}
- (MarklineParam *)param:(NSString *)content {
    MarklineParam *param = [MarklineParam new]; param.content = content; param.maxWidth = self.documentWidth;
    param.fontSize = 16; param.fontName = @"PingFangSC"; param.backgroundColor = UIColor.whiteColor;
    MarklineStyle *style = [MarklineConfig snapshot]; style.showsCodeBlockLanguage = YES;
    style.showsCodeBlockCopyButton = YES; style.codeContentInsets = UIEdgeInsetsMake(8, 8, 8, 8); param.layoutStyle = style;
    param.allowedCustomHTMLTags = @[@"chat-status"];
    MarklineCustomElementProvider *provider = [[MarklineCustomElementProvider alloc] initWithPrepare:^MarklinePreparedCustomElement *(MarklineCustomElementRequest *request, MarklineCustomElementContext *context) {
        UIFont *font = [UIFont systemFontOfSize:13 weight:UIFontWeightMedium];
        double ascent = (24 - ceil(font.lineHeight)) * 0.5 + font.ascender;
        NSString *text = request.body.length ? request.body : @"等待确认";
        return [[MarklinePreparedCustomElement alloc] initWithWidth:90 height:ascent depth:24-ascent markdownRect:CGRectZero accessibilityText:text factory:^UIView *(CGSize size, CGRect markdownRect) {
            UILabel *label = [[UILabel alloc] initWithFrame:(CGRect){CGPointZero, size}];
            label.font = font; label.textAlignment = NSTextAlignmentCenter;
            label.text = text; label.textColor = MLSampleBadgeForeground();
            label.backgroundColor = MLSampleBadgeBackground();
            label.layer.cornerRadius = 5; label.clipsToBounds = YES; return label;
        }];
    }];
    param.customElements = @[[MarklineCustomElementRegistration tag:@"chat-status" structure:MarklineCustomElementStructureInline provider:provider]];
    MLSampleApplyTheme(param, self.traitCollection); return param;
}
- (MLChatMessage *)message:(BOOL)assistant source:(NSString *)source fixture:(NSInteger)fixture {
    MLChatMessage *message = [MLChatMessage new]; message.identifier = NSUUID.UUID.UUIDString;
    message.assistant = assistant; message.source = source; message.fixture = fixture; message.status = @"已完成";
    [self.messages addObject:message]; return message;
}
- (void)resetChat {
    ++self.epoch; self.autoRemaining = 0; [self.timer invalidate]; self.timer = nil;
    [self stopFollowing]; self.pendingInsertions = 0;
    for (MLChatMessage *message in self.messages) { [message.stream cancel]; [message.playback releaseContent]; }
    [self.messages removeAllObjects]; self.active = nil; self.following = YES; self.sampleIndex = 2;
    for (NSUInteger i = 0; i < MIN(2, self.turns.count); ++i) {
        [self message:NO source:self.turns[i][@"question"] fixture:i];
        MLChatMessage *answer = [self message:YES source:self.turns[i][@"answer"] fixture:i]; [self rebuild:answer];
    }
    [self.table reloadData]; [self updateControls];
}
- (void)rebuild:(MLChatMessage *)message {
    NSUInteger epoch = self.epoch, generation = ++message.generation;
    MarklineParam *param = [self param:message.source]; NSString *identifier = message.identifier;
    __weak typeof(self) weakSelf = self;
    dispatch_async(self.buildQueue, ^{
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
        dispatch_async(dispatch_get_main_queue(), ^{
            MLChatViewController *self = weakSelf; if (!self || epoch != self.epoch) return;
            MLChatMessage *current = [self messageForIdentifier:identifier]; if (!current || current.generation != generation) return;
            current.document = document; if (!document) current.status = @"构建失败，可重试";
            [self scheduleRefresh];
        });
    });
}
- (MLChatMessage *)messageForIdentifier:(NSString *)identifier {
    for (MLChatMessage *m in self.messages) if ([m.identifier isEqualToString:identifier]) return m; return nil;
}
- (NSArray<NSString *> *)chunks:(NSString *)source {
    NSMutableArray *result = [NSMutableArray array]; NSUInteger offset = 0, index = 0;
    while (offset < source.length) {
        NSUInteger count = MAX(1, self.chunkSizes[index++ % self.chunkSizes.count].unsignedIntegerValue);
        NSRange range = [source rangeOfComposedCharacterSequencesForRange:NSMakeRange(offset, MIN(count, source.length-offset))];
        [result addObject:[source substringWithRange:range]]; offset = NSMaxRange(range);
    } return result;
}
- (void)sendTapped { self.autoRemaining = 0; [self sendQuestion]; }
- (void)sendQuestion {
    if (!self.turns.count) { self.hint.text = @"QA 数据未加载"; return; }
    [self finishActive:@"已停止"]; self.following = YES;
    NSInteger index = self.sampleIndex++ % self.turns.count;
    NSString *question = [self.input.text stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    if (!question.length) question = self.turns[index][@"question"];
    [self message:NO source:question fixture:index]; MLChatMessage *answer = [self message:YES source:@"" fixture:index];
    self.input.text = @"";
    NSUInteger epoch = self.epoch;
    ++self.pendingInsertions;
    [UIView performWithoutAnimation:^{
        [self.table performBatchUpdates:^{
            [self.table insertRowsAtIndexPaths:@[[NSIndexPath indexPathForRow:self.messages.count-2 inSection:0], [NSIndexPath indexPathForRow:self.messages.count-1 inSection:0]] withRowAnimation:UITableViewRowAnimationNone];
        } completion:^(BOOL finished) {
            if (epoch != self.epoch) return;
            --self.pendingInsertions;
            [self scheduleRefresh];
            if (self.following) [self followLatest];
        }];
    }];
    [self start:answer];
}
- (void)start:(MLChatMessage *)message {
    [message.stream cancel]; ++message.generation;
    [message.playback releaseContent]; message.playback = nil;
    message.stopRequested = NO; message.inputFinished = NO;
    message.source = @""; message.document = nil; message.status = @"正在回答"; message.nextChunk = 0; message.awaiting = NO; message.finishing = NO;
    message.chunks = [self chunks:self.turns[message.fixture][@"answer"]];
    message.stream = [[MarklineStream alloc] initWithParam:[self param:@""] renderObjectReuseEnabled:YES schedulingPolicy:MarklineStreamSchedulingPolicyAdaptive preparesPlayback:YES]; self.active = message;
    message.playback = [[MarklinePlaybackView alloc] initWithFrame:CGRectMake(0, 0, self.documentWidth, 1)];
    message.playback.playbackEnabled = YES; message.playback.playbackRate = 30;
    message.playback.loadingIndicatorEnabled = YES;
    message.playback.textFadeEnabled = YES;
    message.playback.delegate = self;
    [self.timer invalidate]; __weak typeof(self) weakSelf = self;
    self.timer = [NSTimer timerWithTimeInterval:self.interval repeats:YES block:^(NSTimer *timer) { [weakSelf pump]; }];
    [NSRunLoop.mainRunLoop addTimer:self.timer forMode:NSRunLoopCommonModes];
    [self pump]; [self scheduleRefresh]; [self updateControls];
}
// Scrolling, row sizing and conversation state remain business-side responsibilities.
- (void)playbackViewDidChangePresentation:(MarklinePlaybackView *)view {
    for (MLChatMessage *message in self.messages) if (message.playback == view) { [self scheduleRefresh]; break; }
}

- (void)playbackViewDidComplete:(MarklinePlaybackView *)view {
    MLChatMessage *current = nil;
    for (MLChatMessage *message in self.messages) if (message.playback == view) { current = message; break; }
    if (!current || !current.inputFinished) return;
    NSUInteger generation = current.generation;
    __weak typeof(self) weakSelf = self;
    dispatch_async(dispatch_get_main_queue(), ^{
        MLChatViewController *owner = weakSelf;
        if (!owner || current.generation != generation || current.playback != view || [owner messageForIdentifier:current.identifier] != current) return;
        view.delegate = nil; current.playback = nil;
        if (!current.stopRequested) current.status = @"已完成";
        [owner scheduleRefresh]; [owner updateControls]; [owner continueConversationAfter:current];
    });
}

- (void)traitCollectionDidChange:(UITraitCollection *)previous {
    [super traitCollectionDidChange:previous];
    if (!previous || ![self.traitCollection hasDifferentColorAppearanceComparedToTraitCollection:previous]) return;
    for (MLChatMessage *message in self.messages) {
        if (!message.assistant) continue;
        if (message == self.active && !message.inputFinished) {
            // Re-seed the stream with all accepted input; keep its remaining chunk index and timer.
            BOOL finishing = message.finishing;
            NSString *status = message.status;
            [message.stream cancel];
            MarklineStream *source = [[MarklineStream alloc] initWithParam:[self param:@""] renderObjectReuseEnabled:YES schedulingPolicy:MarklineStreamSchedulingPolicyAdaptive preparesPlayback:YES];
            message.stream = source;
            message.awaiting = YES;
            message.finishing = NO;
            NSUInteger generation = message.generation, epoch = self.epoch;
            NSString *identifier = message.identifier;
            __weak typeof(self) weakSelf = self;
            [source replaceContent:message.source completion:^(MarklineStreamUpdate *update) {
                MLChatViewController *owner = weakSelf;
                MLChatMessage *current = [owner messageForIdentifier:identifier];
                if (!owner || owner.epoch != epoch || current.stream != source || current.generation != generation) return;
                if (update.published) {
                    [current.playback bindDocument:update.document];
                    [current.playback showAll];
                }
                [owner accept:update source:source identifier:identifier generation:generation epoch:epoch];
                if (finishing && owner.active == current) [owner finishActive:status];
            }];
        } else {
            [message.playback showAll];
            [message.playback releaseContent];
            message.playback = nil;
            [self rebuild:message];
        }
    }
    [self.table reloadData];
}

- (void)pump {
    MLChatMessage *message = self.active;
    if (!message || message.awaiting || message.finishing) return;
    if (message.nextChunk == message.chunks.count) { [self finishActive:@"已完成"]; return; }
    message.awaiting = YES; MarklineStream *source = message.stream; NSUInteger generation = message.generation, epoch = self.epoch;
    NSString *identifier = message.identifier, *chunk = message.chunks[message.nextChunk++];
    message.source = [message.source stringByAppendingString:chunk];
    __weak typeof(self) weakSelf = self;
    [source appendChunk:chunk completion:^(MarklineStreamUpdate *update) {
        [weakSelf accept:update source:source identifier:identifier generation:generation epoch:epoch];
    }];
}
- (void)accept:(MarklineStreamUpdate *)update source:(MarklineStream *)source identifier:(NSString *)identifier generation:(NSUInteger)generation epoch:(NSUInteger)epoch {
    MLChatMessage *message = [self messageForIdentifier:identifier];
    if (epoch != self.epoch || !message || message.generation != generation || message.stream != source) return;
    message.awaiting = NO;
    if (update.isFinal) message.inputFinished = YES;
    if (update.published) {
        message.document = update.document;
        [message.playback applyStreamUpdate:update replacingContent:NO];
        if (message.stopRequested) [message.playback showAll];
    }
    else if (update.status == MarklineStreamRenderStatusBuildFailed) {
        message.status = @"构建失败，可重试"; [source cancel]; message.stream = nil;
        if (self.active == message) { self.active = nil; self.autoRemaining = 0; [self.timer invalidate]; self.timer = nil; }
    }
    if (update.isFinal) {
        message.stream = nil;
        if (self.active == message) {
            self.active = nil;
            if (!message.stopRequested && message.playback && !message.playback.isPlaybackComplete) message.status = @"展示中";
        }
    }
    [self scheduleRefresh]; [self updateControls];
}
- (void)continueConversationAfter:(MLChatMessage *)message {
    if (self.autoRemaining <= 0 || self.active || self.messages.lastObject != message) return;
    --self.autoRemaining;
    NSUInteger epoch = self.epoch, generation = message.generation;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.8 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
        if (epoch == self.epoch && generation == message.generation && self.autoRemaining > 0 && !self.active && self.messages.lastObject == message)
            [self sendQuestion];
    });
}
- (void)finishActive:(NSString *)status {
    [self.timer invalidate]; self.timer = nil;
    MLChatMessage *message = self.active; if (!message || message.finishing) return;
    message.finishing = YES; message.status = status;
    message.stopRequested = ![status isEqualToString:@"已完成"];
    MarklineStream *source = message.stream; NSUInteger generation = message.generation, epoch = self.epoch;
    NSString *identifier = message.identifier; __weak typeof(self) weakSelf = self;
    [source finishWithCompletion:^(MarklineStreamUpdate *update) {
        [weakSelf accept:update source:source identifier:identifier generation:generation epoch:epoch];
    }]; [self updateControls];
}
- (void)stopAnswer {
    self.autoRemaining = 0; [self finishActive:@"已停止"];
    for (MLChatMessage *message in self.messages) [message.playback showAll];
}
- (void)retryAnswer {
    self.autoRemaining = 0; [self finishActive:@"已停止"];
    for (MLChatMessage *message in self.messages.reverseObjectEnumerator) if (message.assistant) { [self start:message]; [self scheduleRefresh]; break; }
}
- (void)runConversation { self.autoRemaining = 5; [self sendQuestion]; }
- (BOOL)textFieldShouldReturn:(UITextField *)textField { self.autoRemaining = 0; [self sendQuestion]; return YES; }
- (void)scheduleRefresh {
    if (self.refreshScheduled) return; self.refreshScheduled = YES;
    __weak typeof(self) weakSelf = self;
    dispatch_async(dispatch_get_main_queue(), ^{ weakSelf.refreshScheduled = NO; [weakSelf refreshRows]; });
}
- (void)refreshRows {
    if (!self.view.window || self.pendingInsertions > 0) return;
    NSIndexPath *anchor = self.table.indexPathsForVisibleRows.firstObject;
    CGFloat offset = anchor ? self.table.contentOffset.y - [self.table rectForRowAtIndexPath:anchor].origin.y : 0;
    BOOL heightChanged = NO;
    for (MLChatMessage *message in self.messages) {
        CGFloat height = [self heightForMessage:message];
        if (fabs(message.rowHeight - height) > 0.5) heightChanged = YES;
        message.rowHeight = height;
    }
    for (MLChatCell *cell in self.table.visibleCells) if (cell.message) [cell bind:cell.message delegate:self];
    if (heightChanged) {
        self.adjustingRows = YES;
        [UIView performWithoutAnimation:^{ [self.table beginUpdates]; [self.table endUpdates]; [self.table layoutIfNeeded]; }];
        if (anchor && anchor.row < self.messages.count) {
            CGFloat y = [self.table rectForRowAtIndexPath:anchor].origin.y + offset;
            CGFloat maxY = MAX(0, self.table.contentSize.height-self.table.bounds.size.height);
            self.table.contentOffset = CGPointMake(0, MAX(0, MIN(y, maxY)));
        }
        self.adjustingRows = NO;
    }
    if (self.following && !self.table.dragging && !self.table.decelerating) [self followLatest];
}
- (void)stopFollowing {
    [self.followTimer invalidate]; self.followTimer = nil; self.lastFollowTime = 0;
}
- (void)followLatest {
    if (self.followTimer || !self.following || self.pendingInsertions > 0) return;
    self.lastFollowTime = CACurrentMediaTime();
    __weak typeof(self) weakSelf = self;
    self.followTimer = [NSTimer timerWithTimeInterval:1.0/60 repeats:YES block:^(NSTimer *timer) { [weakSelf advanceFollowing]; }];
    [NSRunLoop.mainRunLoop addTimer:self.followTimer forMode:NSRunLoopCommonModes];
}
- (void)advanceFollowing {
    if (!self.table.window || !self.following || self.table.dragging || self.table.decelerating) { [self stopFollowing]; return; }
    CGFloat bottom = MAX(0, self.table.contentSize.height-self.table.bounds.size.height);
    CGFloat delta = bottom - self.table.contentOffset.y;
    if (fabs(delta) < 0.5) { self.table.contentOffset = CGPointMake(0, bottom); [self stopFollowing]; return; }
    CFTimeInterval now = CACurrentMediaTime();
    CGFloat elapsed = MIN(0.05, now - self.lastFollowTime); self.lastFollowTime = now;
    self.table.contentOffset = CGPointMake(0, self.table.contentOffset.y + delta * (1 - exp(-elapsed * 16)));
}
- (void)scrollToBottom {
    [self stopFollowing];
    [self.table layoutIfNeeded]; CGFloat bottom = MAX(0, self.table.contentSize.height-self.table.bounds.size.height);
    self.table.contentOffset = CGPointMake(0, bottom);
}
- (void)scrollViewWillBeginDragging:(UIScrollView *)scrollView { self.following = NO; [self stopFollowing]; [self updateControls]; }
- (void)jumpToLatest { self.following = YES; [self scrollToBottom]; [self updateControls]; }
- (void)scrollViewDidScroll:(UIScrollView *)scrollView {
    if (!self.adjustingRows && (scrollView.dragging || scrollView.decelerating)) {
        self.following = scrollView.contentSize.height-scrollView.contentOffset.y-scrollView.bounds.size.height < 48;
        [self updateControls];
    }
}
- (void)updateControls {
    self.stop.enabled = self.active != nil && !self.active.finishing;
    BOOL presenting = NO;
    for (MLChatMessage *message in self.messages) if (message.playback.isPlaying) presenting = YES;
    if (presenting) self.stop.enabled = YES;
    self.retry.enabled = self.messages.count > 0;
    self.latest.hidden = self.following;
    self.hint.text = self.active ? @"本地模拟 · 接收中" : presenting ? @"本地模拟 · 展示中" : @"本地模拟 · 就绪";
}
- (NSInteger)tableView:(UITableView *)tableView numberOfRowsInSection:(NSInteger)section { return self.messages.count; }
- (CGFloat)tableView:(UITableView *)tableView heightForRowAtIndexPath:(NSIndexPath *)indexPath {
    MLChatMessage *message = self.messages[indexPath.row];
    if (message.rowHeight <= 0) message.rowHeight = [self heightForMessage:message];
    return message.rowHeight;
}
- (CGFloat)heightForMessage:(MLChatMessage *)message {
    if (message.assistant) return 60 + MAX(24, message.displayHeight);
    CGRect rect = [message.source boundingRectWithSize:CGSizeMake(MAX(80, self.table.bounds.size.width-104), CGFLOAT_MAX) options:NSStringDrawingUsesLineFragmentOrigin attributes:@{NSFontAttributeName:[UIFont systemFontOfSize:16]} context:nil];
    return ceil(rect.size.height) + 36;
}
- (UITableViewCell *)tableView:(UITableView *)tableView cellForRowAtIndexPath:(NSIndexPath *)indexPath {
    MLChatCell *cell = [tableView dequeueReusableCellWithIdentifier:@"chat" forIndexPath:indexPath];
    [cell bind:self.messages[indexPath.row] delegate:self]; return cell;
}
- (MarklineEventDisposition)marklineView:(MarklineView *)view onEvent:(MarklineEvent *)event { return MarklineEventDispositionContinue; }
- (void)marklineView:(MarklineView *)view onDefaultAction:(MarklineEvent *)event decision:(MarklineDefaultActionDecision *)decision {}
- (void)marklineView:(MarklineView *)view didChangeState:(MarklineState)state {
    if (state == MarklineStateSelecting) { self.following = NO; [self updateControls]; }
}
- (void)viewDidAppear:(BOOL)animated { [super viewDidAppear:animated]; [self scheduleRefresh]; }
- (void)viewWillDisappear:(BOOL)animated { [super viewWillDisappear:animated]; self.following = NO; [self stopAnswer]; [self stopFollowing]; }
- (void)dealloc { [self.followTimer invalidate]; [self.timer invalidate]; for (MLChatMessage *message in self.messages) [message.stream cancel]; [NSNotificationCenter.defaultCenter removeObserver:self]; }
@end
