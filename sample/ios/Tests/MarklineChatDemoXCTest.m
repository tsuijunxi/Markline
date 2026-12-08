//
//  MarklineChatDemoXCTest.m
//  Markline
//
//  Created by tsuijunxi on 11/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import <XCTest/XCTest.h>
#import <Markline/Markline.h>
#import <math.h>
#import "MarklineSelectView.h"
#import "../Markline/MLChatViewController.h"

@interface MLChatViewController (ChatPlaybackTests)
- (void)runConversation;
- (void)scrollViewWillBeginDragging:(UIScrollView *)scrollView;
@end

@interface MarklineView (ChatSelectionTests)
- (void)beginSelectionGestureAtViewPoint:(CGPoint)point preferCurrentSelectionHost:(BOOL)preferCurrentSelectionHost;
- (void)endSelectionGesture;
@end

@interface MarklineChatDemoXCTest : XCTestCase
@end
@implementation MarklineChatDemoXCTest
- (void)main:(dispatch_block_t)block {
    if (NSThread.isMainThread) block(); else dispatch_sync(dispatch_get_main_queue(), block);
}
- (BOOL)wait:(BOOL (^)(void))condition {
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:20];
    while (deadline.timeIntervalSinceNow > 0) {
        __block BOOL ready = NO; [self main:^{ ready = condition(); }]; if (ready) return YES;
        if (NSThread.isMainThread) [NSRunLoop.mainRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.025]];
        else [NSThread sleepForTimeInterval:0.025];
    } return NO;
}
- (UIWindow *)window:(MLChatViewController *)chat {
    __block UIWindow *window;
    [self main:^{
        if (@available(iOS 13.0, *)) {
            for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) if ([scene isKindOfClass:UIWindowScene.class]) {
                window = [[UIWindow alloc] initWithWindowScene:(UIWindowScene *)scene]; break;
            }
        }
        if (!window) window = [[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
        window.rootViewController = [[UINavigationController alloc] initWithRootViewController:chat];
        [window makeKeyAndVisible]; [window layoutIfNeeded]; [chat.view layoutIfNeeded];
    }]; return window;
}
- (BOOL)historyReady:(MLChatViewController *)chat {
    NSArray *messages = [chat valueForKey:@"messages"];
    if (messages.count != 4) return NO;
    for (id message in messages) if ([[message valueForKey:@"assistant"] boolValue]) {
        MarklineDocument *document = [message valueForKey:@"document"];
        if (!document || fabs([[message valueForKey:@"rowHeight"] doubleValue] - (60 + MAX(24, document.height))) > 0.5) return NO;
    }
    UITableView *table = [chat valueForKey:@"table"];
    return fabs(table.contentOffset.y - MAX(0, table.contentSize.height-table.bounds.size.height)) < 1;
}
- (void)snapshot:(UIWindow *)window name:(NSString *)name {
    [self main:^{
        UIGraphicsImageRenderer *renderer = [[UIGraphicsImageRenderer alloc] initWithBounds:window.bounds];
        UIImage *image = [renderer imageWithActions:^(UIGraphicsImageRendererContext *context) { [window drawViewHierarchyInRect:window.bounds afterScreenUpdates:YES]; }];
        XCTAttachment *attachment = [XCTAttachment attachmentWithImage:image]; attachment.name = name;
        attachment.lifetime = XCTAttachmentLifetimeKeepAlways; [self addAttachment:attachment];
        [UIImagePNGRepresentation(image) writeToFile:[NSTemporaryDirectory() stringByAppendingPathComponent:[name stringByAppendingString:@".png"]] atomically:YES];
    }];
}
- (void)testDraggingSelectionOutsideContentAndBackKeepsTheSelection {
    [self main:^{
        MarklineParam *param = [MarklineParam new]; param.content = @"alpha\n\nbeta"; param.maxWidth = 240; param.fontSize = 16;
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
        MarklineView *body = [[MarklineView alloc] initWithDocument:document];
        body.frame = CGRectMake(0, 0, 240, document.height);
        XCTAssertTrue([body selectAllText]);
        MarklineSelectView *selection = [body valueForKey:@"selectView"];
        CGRect first = selection.rects.firstObject.CGRectValue;
        CGPoint start = CGPointMake(CGRectGetMidX(first), CGRectGetMidY(first));
        [selection fireEvent:MarklineSelectEventStartSelection info:@{@"point": @(start), @"viewPoint": @(start)}];
        XCTAssertEqualObjects(body.selectedText, @"alpha");
        CGPoint above = CGPointMake(-100, -100);
        [selection fireEvent:MarklineSelectEventChangeSelection info:@{@"point": @(above), @"viewPoint": @(above)}];
        XCTAssertTrue(selection.hasSelection); XCTAssertEqualObjects(body.selectedText, @"alpha");
        CGPoint below = CGPointMake(340, document.height + 100);
        [selection fireEvent:MarklineSelectEventChangeSelection info:@{@"point": @(below), @"viewPoint": @(below)}];
        XCTAssertTrue(selection.hasSelection); XCTAssertEqualObjects(body.selectedText, @"alpha\n\nbeta");
        [selection fireEvent:MarklineSelectEventChangeSelection info:@{@"point": @(start), @"viewPoint": @(start)}];
        XCTAssertEqualObjects(body.selectedText, @"alpha");
        [selection fireEvent:MarklineSelectEventFinishSelection info:@{@"point": @(below), @"viewPoint": @(below)}];
        XCTAssertTrue(selection.hasSelection); XCTAssertEqualObjects(body.selectedText, @"alpha\n\nbeta");
        [body cancelSelection]; XCTAssertFalse(selection.hasSelection);
    }];
}

- (void)testChatSelectionLocksListPanOnlyDuringActiveDrag {
    MLChatViewController *chat = [MLChatViewController new];
    UIWindow *window = [self window:chat];
    @try {
        XCTAssertTrue([self wait:^BOOL{ return [self historyReady:chat]; }]);
        [self main:^{
            UITableView *table = [chat valueForKey:@"table"];
            MarklineView *body = nil;
            for (UITableViewCell *cell in table.visibleCells) {
                MarklineView *candidate = [cell valueForKey:@"markdown"];
                if (candidate && !candidate.hidden && candidate.superview) body = candidate;
            }
            XCTAssertNotNil(body);
            if (!body) return;
            XCTAssertTrue(table.panGestureRecognizer.enabled);
            XCTAssertTrue([body selectAllText]);
            [body beginSelectionGestureAtViewPoint:CGPointMake(40, 20) preferCurrentSelectionHost:YES];
            XCTAssertFalse(table.panGestureRecognizer.enabled);
            XCTAssertTrue(table.scrollEnabled); // Edge-selection autoscroll still uses contentOffset.
            CGFloat previous = table.contentOffset.y;
            [table setContentOffset:CGPointMake(0, MAX(0, previous - 5)) animated:NO];
            XCTAssertLessThan(table.contentOffset.y, previous);
            [body endSelectionGesture];
            XCTAssertTrue(table.panGestureRecognizer.enabled);
            XCTAssertGreaterThan(body.selectedText.length, 0u);
            [body beginSelectionGestureAtViewPoint:CGPointMake(40, 20) preferCurrentSelectionHost:YES];
            XCTAssertFalse(table.panGestureRecognizer.enabled);
            [body cancelSelection];
            XCTAssertTrue(table.panGestureRecognizer.enabled);
        }];
    } @finally { [self main:^{ window.hidden = YES; window.rootViewController = nil; }]; }
}

- (void)testNestedScrollPanStateRestoresOnDetachAndRepeatedBegin {
    [self main:^{
        MarklineParam *param = [MarklineParam new]; param.content = @"Selectable text"; param.maxWidth = 240;
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
        MarklineView *body = [[MarklineView alloc] initWithDocument:document];
        UIScrollView *outer = [[UIScrollView alloc] initWithFrame:CGRectMake(0, 0, 300, 400)];
        UIScrollView *inner = [[UIScrollView alloc] initWithFrame:outer.bounds];
        [outer addSubview:inner]; [inner addSubview:body];
        outer.panGestureRecognizer.enabled = NO;
        [body beginSelectionGestureAtViewPoint:CGPointMake(20, 10) preferCurrentSelectionHost:NO];
        [body beginSelectionGestureAtViewPoint:CGPointMake(30, 10) preferCurrentSelectionHost:NO];
        XCTAssertFalse(inner.panGestureRecognizer.enabled);
        XCTAssertFalse(outer.panGestureRecognizer.enabled);
        [body removeFromSuperview];
        XCTAssertTrue(inner.panGestureRecognizer.enabled);
        XCTAssertFalse(outer.panGestureRecognizer.enabled);
        [body endSelectionGesture];
        XCTAssertTrue(inner.panGestureRecognizer.enabled);
    }];
}

- (void)testStoppedAnswerMatchesOrdinaryBuildAndRetryKeepsMessageIdentity {
    MLChatViewController *chat = [MLChatViewController new]; UIWindow *window = [self window:chat];
    @try {
        XCTAssertTrue([self wait:^BOOL{ return [self historyReady:chat]; }]);
        [self main:^{ [(UIButton *)[chat valueForKey:@"send"] sendActionsForControlEvents:UIControlEventTouchUpInside]; }];
        XCTAssertTrue([self wait:^BOOL{ return [[[chat valueForKey:@"messages"] lastObject] valueForKey:@"source"] && [[[[chat valueForKey:@"messages"] lastObject] valueForKey:@"source"] length] > 80; }]);
        [self main:^{ [(UIButton *)[chat valueForKey:@"stop"] sendActionsForControlEvents:UIControlEventTouchUpInside]; }];
        XCTAssertTrue([self wait:^BOOL{ return [chat valueForKey:@"active"] == nil; }]);
        __block MarklineDocument *document; __block NSString *source, *identifier;
        [self main:^{
            id last = [[chat valueForKey:@"messages"] lastObject]; document = [last valueForKey:@"document"];
            source = [last valueForKey:@"source"]; identifier = [last valueForKey:@"identifier"];
        }];
        MarklineParam *param = document.param; param.content = source;
        MarklineDocument *full = [MarklineEngine buildDocumentWithParam:param];
        XCTAssertNotNil(full); XCTAssertEqualObjects(full.rawContent, document.rawContent); XCTAssertEqualWithAccuracy(full.height, document.height, 0.1);
        [self snapshot:window name:@"chat-stopped"];
        [self main:^{ [(UIButton *)[chat valueForKey:@"retry"] sendActionsForControlEvents:UIControlEventTouchUpInside]; }];
        XCTAssertTrue([self wait:^BOOL{ return [[[[chat valueForKey:@"messages"] lastObject] valueForKey:@"source"] length] > 0; }]);
        [self main:^{
            NSArray *messages = [chat valueForKey:@"messages"]; XCTAssertEqual(messages.count, 6);
            XCTAssertEqualObjects([messages.lastObject valueForKey:@"identifier"], identifier);
        }];
    } @finally { [self main:^{ window.hidden = YES; window.rootViewController = nil; }]; }
}
- (void)testPlaybackSizesRowsProgressivelyAndWaitsBeforeNextQuestion {
    MLChatViewController *chat = [MLChatViewController new]; UIWindow *window = [self window:chat];
    @try {
        XCTAssertTrue([self wait:^BOOL{ return [self historyReady:chat]; }]);
        [self main:^{ [chat setValue:@0 forKey:@"sampleIndex"]; [chat runConversation]; }];
        __block BOOL sawPartialHeight = NO;
        __block CGFloat previousOffset = NAN, largestStep = 0;
        XCTAssertTrue([self wait:^BOOL{
            NSArray *messages = [chat valueForKey:@"messages"];
            id answer = messages.lastObject;
            MarklinePlaybackView *playback = [answer valueForKey:@"playback"];
            MarklineDocument *document = [answer valueForKey:@"document"];
            UITableView *table = [chat valueForKey:@"table"];
            CGFloat offset = table.contentOffset.y;
            if (isfinite(previousOffset)) {
                CGFloat step = fabs(offset - previousOffset);
                largestStep = MAX(largestStep, step);
            }
            previousOffset = offset;
            if (playback.isPlaying && playback.displayHeight > 0 && playback.displayHeight + 1 < document.height) {
                sawPartialHeight = YES;
                CGFloat row = [table rectForRowAtIndexPath:[NSIndexPath indexPathForRow:messages.count-1 inSection:0]].size.height;
                // Refresh is queued on the main run loop; allow one line of height lag.
                XCTAssertLessThanOrEqual(fabs(row - (60 + MAX(24, playback.displayHeight))), 45);
            }
            return [[answer valueForKey:@"inputFinished"] boolValue];
        }]);
        [self main:^{
            NSArray *messages = [chat valueForKey:@"messages"];
            XCTAssertEqual(messages.count, 6);
            XCTAssertNotNil([messages.lastObject valueForKey:@"playback"], @"Input completion must not skip pending playback");
            XCTAssertTrue(sawPartialHeight); XCTAssertLessThan(largestStep, 90);
            [chat setValue:@0 forKey:@"autoRemaining"];
            [self snapshot:window name:@"chat-playback-progress"];
            UITableView *table = [chat valueForKey:@"table"];
            [chat scrollViewWillBeginDragging:table]; table.contentOffset = CGPointZero;
        }];
        NSDate *anchorDeadline = [NSDate dateWithTimeIntervalSinceNow:0.4];
        XCTAssertTrue([self wait:^BOOL{ return anchorDeadline.timeIntervalSinceNow <= 0; }]);
        [self main:^{
            XCTAssertEqualWithAccuracy([(UITableView *)[chat valueForKey:@"table"] contentOffset].y, 0, 0.5);
            [(UIButton *)[chat valueForKey:@"stop"] sendActionsForControlEvents:UIControlEventTouchUpInside];
        }];
        XCTAssertTrue([self wait:^BOOL{ return [[[chat valueForKey:@"messages"] lastObject] valueForKey:@"playback"] == nil; }]);
        [self main:^{
            UITableView *table = [chat valueForKey:@"table"];
            XCTAssertEqualWithAccuracy(table.contentOffset.y, 0, 0.5);
            XCTAssertEqual([[chat valueForKey:@"messages"] count], 6);
        }];
        [self snapshot:window name:@"chat-playback-history-anchor"];
    } @finally { [self main:^{ window.hidden = YES; window.rootViewController = nil; }]; }
}
- (void)testAutomaticConversationAdvancesAfterNaturalPlaybackCompletion {
    MLChatViewController *chat = [MLChatViewController new]; UIWindow *window = [self window:chat];
    @try {
        XCTAssertTrue([self wait:^BOOL{ return [self historyReady:chat]; }]);
        [self main:^{ [chat setValue:@0 forKey:@"sampleIndex"]; [chat runConversation]; [chat setValue:@2 forKey:@"autoRemaining"]; }];
        XCTAssertTrue([self wait:^BOOL{ return [[chat valueForKey:@"messages"] count] == 8; }]);
        [self main:^{
            NSArray *messages = [chat valueForKey:@"messages"];
            id firstAnswer = messages[5];
            XCTAssertTrue([[firstAnswer valueForKey:@"inputFinished"] boolValue]);
            XCTAssertNil([firstAnswer valueForKey:@"playback"]);
            XCTAssertEqualObjects([firstAnswer valueForKey:@"status"], @"已完成");
            [chat setValue:@0 forKey:@"autoRemaining"];
            [(UIButton *)[chat valueForKey:@"stop"] sendActionsForControlEvents:UIControlEventTouchUpInside];
        }];
    } @finally { [self main:^{ window.hidden = YES; window.rootViewController = nil; }]; }
}
- (void)testLongAnswerContinuesBeyondReferenceAndRetainsPlaybackAcrossReuse {
    MLChatViewController *chat = [MLChatViewController new]; UIWindow *window = [self window:chat];
    @try {
        XCTAssertTrue([self wait:^BOOL{ return [self historyReady:chat]; }]);
        [self main:^{
            [chat setValue:@3 forKey:@"sampleIndex"];
            [(UIButton *)[chat valueForKey:@"send"] sendActionsForControlEvents:UIControlEventTouchUpInside];
        }];
        XCTAssertTrue([self wait:^BOOL{
            id answer = [[chat valueForKey:@"messages"] lastObject];
            MarklineDocument *document = [answer valueForKey:@"document"];
            return [document.rawContent containsString:@"消息复用"] && ![[answer valueForKey:@"inputFinished"] boolValue];
        }], @"A reference near the beginning must not hold back subsequent paragraphs");
        __block MarklinePlaybackView *playback;
        [self main:^{
            playback = [[[chat valueForKey:@"messages"] lastObject] valueForKey:@"playback"];
            XCTAssertNotNil(playback);
        }];
        [self snapshot:window name:@"chat-long-answer-progress"];
        [self main:^{
            UITableView *table = [chat valueForKey:@"table"];
            [chat scrollViewWillBeginDragging:table]; table.contentOffset = CGPointZero; [table layoutIfNeeded];
        }];
        NSDate *historyDeadline = [NSDate dateWithTimeIntervalSinceNow:0.4];
        XCTAssertTrue([self wait:^BOOL{ return historyDeadline.timeIntervalSinceNow <= 0; }]);
        [self main:^{
            UITableView *table = [chat valueForKey:@"table"];
            XCTAssertEqualWithAccuracy(table.contentOffset.y, 0, 0.5);
            table.contentOffset = CGPointMake(0, MAX(0, table.contentSize.height-table.bounds.size.height));
            [table layoutIfNeeded];
            XCTAssertEqual([[[chat valueForKey:@"messages"] lastObject] valueForKey:@"playback"], playback);
            XCTAssertNotNil(playback.superview);
            [(UIButton *)[chat valueForKey:@"stop"] sendActionsForControlEvents:UIControlEventTouchUpInside];
        }];
        XCTAssertTrue([self wait:^BOOL{ return [chat valueForKey:@"active"] == nil && [[[chat valueForKey:@"messages"] lastObject] valueForKey:@"playback"] == nil; }]);
    } @finally { [self main:^{ window.hidden = YES; window.rootViewController = nil; }]; }
}
- (void)testResetRejectsLatePublications {
    MLChatViewController *chat = [MLChatViewController new]; UIWindow *window = [self window:chat];
    @try {
        XCTAssertTrue([self wait:^BOOL{ return [self historyReady:chat]; }]);
        [self main:^{
            UIButton *send = [chat valueForKey:@"send"]; [send sendActionsForControlEvents:UIControlEventTouchUpInside]; [send sendActionsForControlEvents:UIControlEventTouchUpInside];
            XCTAssertEqual([[chat valueForKey:@"messages"] count], 8);
            [chat.navigationItem.rightBarButtonItems.firstObject.target performSelector:chat.navigationItem.rightBarButtonItems.firstObject.action];
        }];
        XCTAssertTrue([self wait:^BOOL{ return [self historyReady:chat] && [chat valueForKey:@"active"] == nil; }]);
        [self snapshot:window name:@"chat-reset"];
    } @finally { [self main:^{ window.hidden = YES; window.rootViewController = nil; }]; }
}
@end
