//
//  MarklineRenderCorpusXCTest.mm
//  Markline
//
//  Created by tsuijunxi on 11/12/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import <XCTest/XCTest.h>
#import <UIKit/UIKit.h>
#import <QuartzCore/QuartzCore.h>
#import <CommonCrypto/CommonDigest.h>
#import <WebKit/WebKit.h>
#import "MarklineEngine.h"
#import "MarklineParam.h"
#import "MarklineStream.h"
#import "MarklineView.h"
#import "MarklinePlaybackView.h"
#import "ImageDownloaderDelegate.h"
#import "BlockContainerView.h"
#include "RenderDocument.h"
#include "RenderPlan.h"
#include "BlockContainerMountSpec.h"
#include "ResourceSizeRegistry.h"
#include <algorithm>
#include <cmath>
#include <exception>
#include <memory>

@interface MarklineDocument (MLCorpusCore)
@property (nonatomic, readonly) std::shared_ptr<md::RenderDocument> document;
@end

@interface MarklineView (MLCorpusCore)
@property (nonatomic, readonly) std::shared_ptr<md::RenderDocument> document;
@property (nonatomic, readonly) NSMutableDictionary<NSString *, BlockContainerView *> *blockContainers;
@end

@interface MarklinePlaybackView (MLCorpusClock)
- (void)advancePlayback:(NSTimeInterval)elapsed;
@end

static const CGFloat MLCWidth = 360;
static const CGFloat MLCViewportHeight = 600;
static const NSTimeInterval MLCCaseTimeout = 90;

@interface MLCLinkedImageLoader : NSObject <ImageDownloaderDelegate, MarklineViewDelegate>
@property (nonatomic, strong) NSMutableArray<NSString *> *urls;
@property (nonatomic, strong) NSMutableArray *completions;
@property (nonatomic, copy) NSString *activatedURL;
@end

@implementation MLCLinkedImageLoader
- (instancetype)init {
    if ((self = [super init])) { _urls = [NSMutableArray array]; _completions = [NSMutableArray array]; }
    return self;
}
- (void)imageView:(UIImageView *)imageView setImageWithUrl:(NSString *)url placeholderImage:(UIImage *)placeholder callback:(void (^)(UIImage *, NSError *))callback {
    [self.urls addObject:url];
    if (callback) [self.completions addObject:[callback copy]];
}
- (MarklineEventDisposition)marklineView:(MarklineView *)view handleEvent:(MarklineEvent *)event {
    if (event.type != MarklineEventTypeActivate) return MarklineEventDispositionContinue;
    self.activatedURL = ((MarklineActivateEvent *)event).target.URL;
    return MarklineEventDispositionHandled;
}
@end

static void MLCMain(dispatch_block_t block) {
    if (NSThread.isMainThread) block();
    else dispatch_sync(dispatch_get_main_queue(), block);
}

static NSString *MLCString(const std::string& value) {
    return [[NSString alloc] initWithBytes:value.data() length:value.size() encoding:NSUTF8StringEncoding] ?: @"";
}

static NSString *MLCSHA(NSData *data) {
    if (!data) return @"";
    unsigned char digest[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(data.bytes, (CC_LONG)data.length, digest);
    NSMutableString *result = [NSMutableString string];
    for (NSUInteger i = 0; i < sizeof(digest); ++i) [result appendFormat:@"%02x", digest[i]];
    return result;
}

static NSString *MLCNormalize(NSString *text) {
    NSString *nfc = [text precomposedStringWithCanonicalMapping] ?: @"";
    // Unicode White_Space plus BOM, including NEL and the non-breaking spaces.
    static NSCharacterSet *whitespace;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        NSMutableCharacterSet *set = [NSCharacterSet.whitespaceAndNewlineCharacterSet mutableCopy];
        [set addCharactersInRange:NSMakeRange(0x85, 1)];
        [set addCharactersInRange:NSMakeRange(0xFEFF, 1)];
        whitespace = [set copy];
    });
    return [[nfc componentsSeparatedByCharactersInSet:whitespace] componentsJoinedByString:@""];
}

static void MLCError(NSMutableArray<NSString *> *errors, NSString *message) {
    [errors addObject:message ?: @"Unknown harness error"];
}

static id MLCNumber(double value) {
    return std::isfinite(value) ? @(value) : (id)NSNull.null;
}

static BOOL MLCFiniteRect(CGRect rect) {
    return std::isfinite(rect.origin.x) && std::isfinite(rect.origin.y) && std::isfinite(rect.size.width) && std::isfinite(rect.size.height) && rect.size.width >= 0 && rect.size.height >= 0;
}

static void MLCCheckRect(const md::FrameRect& rect, NSString *label, NSMutableArray<NSString *> *errors) {
    if (!MLCFiniteRect(CGRectMake(rect.x, rect.y, rect.width, rect.height))) MLCError(errors, [label stringByAppendingString:@": non-finite or negative geometry"]);
}

static BOOL MLCPumpUntil(NSTimeInterval deadline, BOOL (^condition)(void)) {
    while (!condition()) {
        NSTimeInterval remaining = deadline - CACurrentMediaTime();
        if (remaining <= 0) return NO;
        @autoreleasepool {
            [NSRunLoop.mainRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:MIN(0.01, remaining)]];
        }
    }
    return YES;
}

static NSString *const MLCEnvironmentException = @"MarklineCorpusEnvironmentException";

static UIWindowScene *MLCForegroundScene(UIWindow *window) {
    if (!NSThread.isMainThread || UIApplication.sharedApplication.applicationState != UIApplicationStateActive) return nil;
    if (window) return window.windowScene && window.windowScene.activationState == UISceneActivationStateForegroundActive ? window.windowScene : nil;
    for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) if ([scene isKindOfClass:UIWindowScene.class] && scene.activationState == UISceneActivationStateForegroundActive) return (UIWindowScene *)scene;
    return nil;
}

static NSDictionary *MLCEnvironmentState(UIWindow *window) {
    if (!NSThread.isMainThread) return @{@"mainThread": @NO};
    NSMutableArray *scenes = [NSMutableArray array];
    for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) [scenes addObject:@{@"id": scene.session.persistentIdentifier ?: @"", @"state": @(scene.activationState)}];
    return @{@"mainThread": @YES, @"applicationState": @(UIApplication.sharedApplication.applicationState), @"scenes": scenes, @"windowScene": window.windowScene.session.persistentIdentifier ?: @"", @"windowSceneState": window.windowScene ? @(window.windowScene.activationState) : (id)NSNull.null, @"windowHidden": @(window.hidden), @"windowKey": @(window.isKeyWindow)};
}

static UIWindowScene *MLCRequireForeground(UIWindow *window, NSString *phase) {
    UIWindowScene *scene = MLCForegroundScene(window);
    if (!scene) {
        NSDictionary *state = MLCEnvironmentState(window);
        @throw [NSException exceptionWithName:MLCEnvironmentException reason:[NSString stringWithFormat:@"Environment failure at %@: foreground-active application/scene required; %@", phase, state] userInfo:state];
    }
    return scene;
}

static BOOL MLCWaitForForeground(NSMutableArray<NSString *> *errors) {
    if (MLCPumpUntil(CACurrentMediaTime() + 5, ^BOOL{ return MLCForegroundScene(nil) != nil; })) return YES;
    MLCError(errors, [NSString stringWithFormat:@"%@: no foreground-active application/scene within 5 seconds; %@", MLCEnvironmentException, MLCEnvironmentState(nil)]);
    return NO;
}

static BOOL MLCWait(XCTestExpectation *expectation, NSTimeInterval deadline, NSString *label, NSMutableArray<NSString *> *errors) {
    NSTimeInterval remaining = deadline - CACurrentMediaTime();
    if (remaining <= 0 || [XCTWaiter waitForExpectations:@[expectation] timeout:remaining] != XCTWaiterResultCompleted) {
        MLCError(errors, [label stringByAppendingString:@": timeout"]);
        return NO;
    }
    return YES;
}

static NSURL *MLCChild(NSURL *root, NSString *relative, NSMutableArray<NSString *> *errors) {
    if (![relative isKindOfClass:NSString.class] || !relative.length || relative.isAbsolutePath || [NSURL URLWithString:relative].scheme.length) {
        MLCError(errors, @"Expected a relative fixture path");
        return nil;
    }
    NSURL *url = [[root URLByAppendingPathComponent:relative] URLByResolvingSymlinksInPath];
    NSString *prefix = [[[root URLByResolvingSymlinksInPath] path] stringByAppendingString:@"/"];
    if (![url.path hasPrefix:prefix]) {
        MLCError(errors, [@"Fixture escapes root: " stringByAppendingString:relative]);
        return nil;
    }
    return url;
}

static NSURL *MLCOutputRoot(void) {
    NSString *override = NSProcessInfo.processInfo.environment[@"MARKLINE_CORPUS_OUTPUT_ROOT"];
    return override.length ? [NSURL fileURLWithPath:override isDirectory:YES] : [[NSURL fileURLWithPath:NSTemporaryDirectory() isDirectory:YES] URLByAppendingPathComponent:@"markline-corpus" isDirectory:YES];
}

static BOOL MLCMakeDirectory(NSURL *directory, NSMutableArray<NSString *> *errors) {
    NSError *error = nil;
    BOOL ok = [NSFileManager.defaultManager createDirectoryAtURL:directory withIntermediateDirectories:YES attributes:nil error:&error];
    if (!ok) MLCError(errors, [NSString stringWithFormat:@"mkdir %@: %@", directory.path, error]);
    return ok;
}

static void MLCWriteJSON(id object, NSURL *url, NSMutableArray<NSString *> *errors) {
    NSError *error = nil;
    NSData *data = [NSJSONSerialization dataWithJSONObject:object options:NSJSONWritingPrettyPrinted | NSJSONWritingSortedKeys error:&error];
    if (!data || ![data writeToURL:url options:NSDataWritingAtomic error:&error]) MLCError(errors, [NSString stringWithFormat:@"write %@: %@", url.path, error]);
}

static void MLCWritePNG(UIImage *image, NSURL *url, NSMutableArray<NSString *> *errors) {
    NSError *error = nil;
    NSData *data = image ? UIImagePNGRepresentation(image) : nil;
    if (!data || ![data writeToURL:url options:NSDataWritingAtomic error:&error]) MLCError(errors, [NSString stringWithFormat:@"snapshot %@: %@", url.path, error ?: @"No image"]);
}

static NSDictionary *MLCManifest(Class testClass, NSURL **root, NSMutableArray<NSString *> *errors) {
    *root = [[[NSBundle bundleForClass:testClass] resourceURL] URLByAppendingPathComponent:@"render_corpus" isDirectory:YES];
    NSURL *url = [*root URLByAppendingPathComponent:@"manifest.json"];
    NSError *error = nil;
    NSData *data = [NSData dataWithContentsOfURL:url options:0 error:&error];
    id object = data ? [NSJSONSerialization JSONObjectWithData:data options:0 error:&error] : nil;
    if (![object isKindOfClass:NSDictionary.class]) {
        MLCError(errors, [NSString stringWithFormat:@"Invalid manifest %@: %@", url.path, error]);
        return nil;
    }
    NSDictionary *manifest = object;
    if (![manifest[@"schemaVersion"] isEqual:@1]) MLCError(errors, @"manifest.schemaVersion must be 1");
    if (![manifest[@"width"] isEqual:@360] || ![manifest[@"fontSize"] isEqual:@16]) MLCError(errors, @"manifest must use width=360 and fontSize=16");
    if (![manifest[@"cases"] isKindOfClass:NSArray.class]) {
        MLCError(errors, @"manifest.cases must be an array");
        return nil;
    }
    if ([manifest[@"cases"] count] != 20) MLCError(errors, @"manifest.cases must contain exactly 20 entries");
    NSMutableSet *identifiers = [NSMutableSet set];
    for (id entry in manifest[@"cases"]) {
        if (![entry isKindOfClass:NSDictionary.class]) { MLCError(errors, @"Invalid case object"); continue; }
        id identifier = entry[@"id"];
        if (![identifier isKindOfClass:NSString.class] || ![identifier length]) { MLCError(errors, @"Missing case id"); continue; }
        if ([identifiers containsObject:identifier]) MLCError(errors, [@"Duplicate case id: " stringByAppendingString:identifier]);
        [identifiers addObject:identifier];
    }
    return manifest;
}

static NSString *MLCCaseID(NSDictionary *entry, NSUInteger index, NSMutableArray<NSString *> *errors) {
    id identifier = entry[@"id"];
    NSCharacterSet *allowed = [NSCharacterSet characterSetWithCharactersInString:@"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-."];
    if ([identifier isKindOfClass:NSString.class] && [identifier length] && ![identifier isEqual:@"."] && ![identifier isEqual:@".."] && [identifier rangeOfCharacterFromSet:allowed.invertedSet].location == NSNotFound) return identifier;
    MLCError(errors, @"Unsafe or missing case id");
    return [NSString stringWithFormat:@"invalid-case-%lu", (unsigned long)index];
}

static NSString *MLCSource(NSDictionary *entry, NSURL *root, NSMutableArray<NSString *> *errors) {
    for (NSString *key in @[@"id", @"title", @"markdown", @"html", @"sha256"]) {
        if (![entry[key] isKindOfClass:NSString.class] || ![entry[key] length]) MLCError(errors, [@"Missing case field: " stringByAppendingString:key]);
    }
    for (NSString *key in @[@"features", @"sentinels"]) {
        if (![entry[key] isKindOfClass:NSArray.class]) MLCError(errors, [@"Expected array: " stringByAppendingString:key]);
        else for (id value in entry[key]) if (![value isKindOfClass:NSString.class]) MLCError(errors, [@"Expected string entries: " stringByAppendingString:key]);
    }
    NSURL *url = MLCChild(root, entry[@"markdown"], errors);
    NSError *error = nil;
    NSData *data = url ? [NSData dataWithContentsOfURL:url options:0 error:&error] : nil;
    NSString *source = data ? [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] : nil;
    if (!source) { MLCError(errors, [NSString stringWithFormat:@"Read UTF-8 Markdown: %@", error ?: url]); return nil; }
    if (data.length < 8 * 1024 || data.length > 16 * 1024) MLCError(errors, [NSString stringWithFormat:@"Markdown size %lu outside 8-16 KiB", (unsigned long)data.length]);
    NSString *actual = MLCSHA(data);
    NSString *expected = [entry[@"sha256"] isKindOfClass:NSString.class] ? [entry[@"sha256"] lowercaseString] : @"";
    if (![actual isEqual:expected]) MLCError(errors, [NSString stringWithFormat:@"sourceSHA256: expected %@, got %@", expected, actual]);
    return source;
}

@interface MLCLocalImageLoader : NSObject <ImageDownloaderDelegate>
@property (nonatomic, strong) NSURL *root;
@property (nonatomic, strong) NSMutableArray<NSString *> *errors;
@property (nonatomic, strong) NSMapTable<UIImageView *, NSObject *> *requests;
@end

@implementation MLCLocalImageLoader
- (instancetype)init {
    if ((self = [super init])) { _requests = [NSMapTable weakToStrongObjectsMapTable]; _errors = [NSMutableArray array]; }
    return self;
}
- (void)imageView:(UIImageView *)receiver setImageWithUrl:(NSString *)url placeholderImage:(UIImage *)placeholder callback:(void (^)(UIImage *, NSError *))callback {
    MLCMain(^{
        NSObject *token = [NSObject new];
        if (receiver) [self.requests setObject:token forKey:receiver];
        dispatch_async(dispatch_get_main_queue(), ^{
            if (receiver && [self.requests objectForKey:receiver] != token) return;
            NSMutableArray *pathErrors = [NSMutableArray array];
            NSURL *file = MLCChild(self.root, url, pathErrors);
            NSURL *fixture = MLCChild(self.root, @"images/fixture.png", pathErrors);
            if (file && ![file.path isEqual:fixture.path]) { MLCError(pathErrors, [@"Image outside fixture allowlist: " stringByAppendingString:url]); file = nil; }
            UIImage *image = file ? [UIImage imageWithContentsOfFile:file.path] : nil;
            if (!image) MLCError(pathErrors, [@"Local image failed: " stringByAppendingString:url]);
            [self.errors addObjectsFromArray:pathErrors];
            if (receiver) [self.requests removeObjectForKey:receiver];
            if (callback) callback(image, image ? nil : [NSError errorWithDomain:@"MarklineCorpusImage" code:1 userInfo:@{NSLocalizedDescriptionKey: pathErrors.lastObject ?: @"Missing fixture"}]);
        });
    });
}
- (void)cancelImageLoadForImageView:(UIImageView *)receiver {
    MLCMain(^{ [self.requests removeObjectForKey:receiver]; });
}
@end

static MLCLocalImageLoader *MLCInstallImages(NSURL *root, NSMutableArray<NSString *> *errors) {
    MLCLocalImageLoader *loader = [MLCLocalImageLoader new];
    loader.root = root;
    NSURL *url = MLCChild(root, @"images/fixture.png", errors);
    UIImage *image = url ? [UIImage imageWithContentsOfFile:url.path] : nil;
    if (!image || image.size.width <= 0 || image.size.height <= 0) MLCError(errors, @"Missing/invalid images/fixture.png");
    else {
        md::ResourceSize size{image.size.width, image.size.height, 0};
        md::ResourceSizeRegistry::shared().publish("images/fixture.png", size);
        md::ResourceSizeRegistry::shared().publish("./images/fixture.png", size);
    }
    MarklineParam.imageDownloaderDelegate = loader;
    return loader;
}

static MarklineParam *MLCParam(NSString *source) {
    MarklineParam *param = [MarklineParam new];
    param.content = source ?: @"";
    param.maxWidth = MLCWidth;
    param.fontSize = 16;
    param.lineSpace = 0.35;
    param.fontName = @"System";
    param.backgroundColor = UIColor.whiteColor;
    param.foregroundColor = UIColor.blackColor;
    return param;
}

static MarklineDocument *MLCBuild(NSString *source, NSTimeInterval deadline, NSMutableArray<NSString *> *errors) {
    XCTestExpectation *done = [[XCTestExpectation alloc] initWithDescription:@"background full build"];
    __block MarklineDocument *result = nil;
    __block NSString *failure = nil;
    __block BOOL accepting = YES;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        @autoreleasepool {
            MarklineDocument *built = nil;
            NSString *message = nil;
            try {
                @try { built = [MarklineEngine buildDocumentWithParam:MLCParam(source)]; }
                @catch (NSException *exception) { message = exception.description; }
            } catch (const std::exception& exception) { message = MLCString(exception.what()); }
            catch (...) { message = @"Unknown C++ build exception"; }
            dispatch_async(dispatch_get_main_queue(), ^{
                if (accepting) { result = built; failure = message; }
                [done fulfill];
            });
        }
    });
    BOOL completed = MLCWait(done, deadline, @"Background build", errors);
    accepting = NO;
    if (failure) MLCError(errors, failure);
    if (completed && !result) MLCError(errors, @"Background build returned nil");
    return result;
}

@interface MLCCorpusHost : NSObject
@property (nonatomic) BOOL environmentFailure;
@property (nonatomic, strong) UIWindow *window;
@property (nonatomic, strong) UIWindow *previousWindow;
@property (nonatomic, strong) UIViewController *controller;
@property (nonatomic, strong) UIScrollView *scroll;
@property (nonatomic, strong) WKWebView *web;
- (void)open;
- (void)mount:(UIView *)view height:(CGFloat)height;
- (void)showWeb;
- (void)close;
@end

@implementation MLCCorpusHost
- (void)open {
    UIWindowScene *chosen = MLCRequireForeground(nil, @"host.open");
    for (UIWindow *window in chosen.windows) if (window.isKeyWindow) self.previousWindow = window;
    self.window = [[UIWindow alloc] initWithWindowScene:chosen];
    self.window.frame = UIScreen.mainScreen.bounds;
    self.controller = [UIViewController new];
    self.controller.view.backgroundColor = UIColor.whiteColor;
    self.window.rootViewController = self.controller;
    self.scroll = [[UIScrollView alloc] initWithFrame:CGRectMake(0, 0, MLCWidth, MLCViewportHeight)];
    self.scroll.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
    self.scroll.backgroundColor = UIColor.whiteColor;
    self.scroll.showsVerticalScrollIndicator = NO;
    self.scroll.showsHorizontalScrollIndicator = NO;
    self.scroll.clipsToBounds = YES;
    [self.controller.view addSubview:self.scroll];
    [self.window makeKeyAndVisible];
    [self.window layoutIfNeeded];
    MLCRequireForeground(self.window, @"host.open mounted");
}
- (void)mount:(UIView *)view height:(CGFloat)height {
    for (UIView *child in self.scroll.subviews.copy) [child removeFromSuperview];
    self.scroll.hidden = NO;
    self.web.hidden = YES;
    view.frame = CGRectMake(0, 0, MLCWidth, std::isfinite(height) ? MAX(0, height) : 0);
    [self.scroll addSubview:view];
    self.scroll.contentSize = CGSizeMake(MLCWidth, MAX(MLCViewportHeight, view.frame.size.height));
    self.scroll.contentOffset = CGPointZero;
    [view setNeedsLayout];
    [view layoutIfNeeded];
}
- (void)showWeb {
    self.scroll.hidden = YES;
    self.web.hidden = NO;
    [self.controller.view bringSubviewToFront:self.web];
    [self.web layoutIfNeeded];
}
- (void)close {
    [self.web stopLoading];
    self.web.navigationDelegate = nil;
    [self.web removeFromSuperview];
    self.web = nil;
    self.window.hidden = YES;
    self.window.rootViewController = nil;
    self.controller = nil;
    self.scroll = nil;
    self.window = nil;
    [self.previousWindow makeKeyWindow];
    self.previousWindow = nil;
}
@end

static NSMutableDictionary *MLCNative(MarklineDocument *document, NSString *identifier, NSMutableArray<NSString *> *errors) {
    NSMutableArray *headings = [NSMutableArray array];
    NSMutableArray *codes = [NSMutableArray array];
    NSMutableArray *links = [NSMutableArray array];
    NSMutableArray *tasks = [NSMutableArray array];
    NSMutableArray *images = [NSMutableArray array];
    NSMutableArray *containers = [NSMutableArray array];
    for (MarklineHeading *heading in document.headings) {
        [headings addObject:@{@"title": heading.title ?: @"", @"level": @(heading.level)}];
        if (!MLCFiniteRect(heading.rect) || heading.level < 1 || heading.level > 6) MLCError(errors, @"Invalid heading geometry/level");
    }
    for (MarklineCodeBlock *code in document.codeBlocks) [codes addObject:@{@"language": code.language ?: @"", @"text": code.content ?: @""}];
    auto core = document ? document.document : std::shared_ptr<md::RenderDocument>();
    NSString *source = core ? MLCString(core->getSourceContent()) : @"";
    if (!core) MLCError(errors, @"Missing native core publication");
    else {
        const auto snapshot = core->getAccessibilitySnapshot();
        for (const auto& node : snapshot.nodes) {
            MLCCheckRect(node.rect, @"accessibility", errors);
            if (node.role == md::AccessibilityRole::Link) [links addObject:@{@"text": MLCString(node.label), @"url": MLCString(node.url)}];
            if (node.role == md::AccessibilityRole::Task) [tasks addObject:@{@"checked": @(node.checked)}];
        }
        const auto tree = core->getRenderTree();
        if (tree) for (const auto& frame : tree->queryIndex()) {
            if (frame.type != md::FrameTypeCustomView || frame.interactionData().imageResourceId.empty()) continue;
            [images addObject:@{@"alt": MLCString(frame.interactionData().accessibilityLabel.empty() ? frame.textData().text : frame.interactionData().accessibilityLabel), @"url": MLCString(frame.interactionData().imageResourceId), @"width": MLCNumber(frame.rect.width), @"height": MLCNumber(frame.rect.height)}];
        }
        auto plan = core->renderPlan();
        if (!plan || !plan->validate().ready()) MLCError(errors, @"Native render plan validation failed");
        if (plan) for (const auto& command : plan->commands) {
            MLCCheckRect(command.payload.rect, @"render command", errors);
            MLCCheckRect(command.payload.visibleRect, @"render visibleRect", errors);
            if (!std::isfinite(command.payload.baseline)) MLCError(errors, @"Non-finite render baseline");
        }
        auto split = core->getBlockContainerRenderPlanSplit();
        if (split) for (const auto& container : split->containers) {
            const auto& spec = container.spec;
            MLCCheckRect(spec.frame, @"container", errors);
            MLCCheckRect(spec.viewport.contentRect, @"container content", errors);
            MLCCheckRect(spec.viewport.viewportRect, @"container viewport", errors);
            [containers addObject:@{@"kind": spec.kind == md::BlockContainerKind::CodeBlock ? @"code" : @"table", @"x": MLCNumber(spec.frame.x), @"y": MLCNumber(spec.frame.y), @"width": MLCNumber(spec.frame.width), @"height": MLCNumber(spec.frame.height), @"contentWidth": MLCNumber(spec.viewport.contentRect.width)}];
            if (!spec.ready()) MLCError(errors, @"Container mount spec is not ready");
        }
    }
    if (!std::isfinite(document.height) || document.height <= 0 || !std::isfinite(document.width) || fabs(document.width - MLCWidth) > 0.5) MLCError(errors, @"Invalid native document height/width");
    return [@{@"id": identifier, @"sourceSha256": MLCSHA([source dataUsingEncoding:NSUTF8StringEncoding]), @"text": document.rawContent ?: @"", @"headings": headings, @"codes": codes, @"links": links, @"tasks": tasks, @"images": images, @"height": MLCNumber(document.height), @"width": MLCNumber(document.width), @"containers": containers, @"errors": errors} mutableCopy];
}

static NSString *MLCExcerpt(NSString *text, NSUInteger offset) {
    NSUInteger start = offset > 28 ? offset - 28 : 0;
    NSRange range = NSMakeRange(MIN(start, text.length), MIN(80, text.length - MIN(start, text.length)));
    return [text substringWithRange:[text rangeOfComposedCharacterSequencesForRange:range]];
}

static void MLCCompareText(NSString *actual, NSString *expected, NSString *label, NSMutableArray<NSString *> *errors) {
    NSString *left = MLCNormalize(actual);
    NSString *right = MLCNormalize(expected);
    if ([left isEqual:right]) return;
    NSUInteger offset = 0;
    while (offset < MIN(left.length, right.length) && [left characterAtIndex:offset] == [right characterAtIndex:offset]) ++offset;
    MLCError(errors, [NSString stringWithFormat:@"%@: NFC/no-whitespace mismatch at UTF16=%lu (native=%lu reference=%lu); native=%@; reference=%@", label, (unsigned long)offset, (unsigned long)left.length, (unsigned long)right.length, MLCExcerpt(left, offset), MLCExcerpt(right, offset)]);
}

static void MLCCompareRecords(NSArray *actual, NSArray *expected, NSString *kind, NSMutableArray<NSString *> *errors) {
    if (![actual isKindOfClass:NSArray.class] || ![expected isKindOfClass:NSArray.class]) { MLCError(errors, [kind stringByAppendingString:@": expected arrays"]); return; }
    if (actual.count != expected.count) MLCError(errors, [NSString stringWithFormat:@"%@ count: native=%lu reference=%lu", kind, (unsigned long)actual.count, (unsigned long)expected.count]);
    for (NSUInteger i = 0; i < MIN(actual.count, expected.count); ++i) {
        NSDictionary *left = actual[i], *right = expected[i];
        if (![left isKindOfClass:NSDictionary.class] || ![right isKindOfClass:NSDictionary.class]) { MLCError(errors, [kind stringByAppendingString:@": invalid record"]); continue; }
        NSString *textKey = [kind isEqual:@"headings"] ? @"title" : @"text";
        NSString *valueKey = [kind isEqual:@"headings"] ? @"level" : ([kind isEqual:@"codes"] ? @"language" : @"url");
        NSString *label = [NSString stringWithFormat:@"%@[%lu]", kind, (unsigned long)i];
        if (![left[textKey] isKindOfClass:NSString.class] || ![right[textKey] isKindOfClass:NSString.class]) MLCError(errors, [label stringByAppendingString:@": missing text"]);
        else MLCCompareText(left[textKey], right[textKey], label, errors);
        if (![left[valueKey] isEqual:right[valueKey]]) MLCError(errors, [NSString stringWithFormat:@"%@ %@: native=%@ reference=%@", label, valueKey, left[valueKey], right[valueKey]]);
    }
}

static void MLCCompare(NSDictionary *native, NSDictionary *reference, NSArray *sentinels, NSMutableArray<NSString *> *errors) {
    if (![reference[@"text"] isKindOfClass:NSString.class]) MLCError(errors, @"Reference text missing");
    else MLCCompareText(native[@"text"], reference[@"text"], @"Full text", errors);
    for (NSString *key in @[@"headings", @"codes", @"links"]) MLCCompareRecords(native[key], reference[key], key, errors);
    if (![reference[@"tasks"] isKindOfClass:NSArray.class]) MLCError(errors, @"Missing reference tasks array");
    else {
        NSArray *tasks = reference[@"tasks"], *nativeTasks = native[@"tasks"];
        if (tasks.count != nativeTasks.count) MLCError(errors, [NSString stringWithFormat:@"Task count: native=%lu reference=%lu", (unsigned long)nativeTasks.count, (unsigned long)tasks.count]);
        for (NSUInteger i = 0; i < MIN(tasks.count, nativeTasks.count); ++i) {
            id task = tasks[i];
            if (![task isKindOfClass:NSDictionary.class] || ![task[@"checked"] isKindOfClass:NSNumber.class]) MLCError(errors, @"Invalid reference task checked state");
            else if ([task[@"checked"] boolValue] != [nativeTasks[i][@"checked"] boolValue]) MLCError(errors, [NSString stringWithFormat:@"Task %lu checked state differs", (unsigned long)i]);
        }
    }
    NSArray *images = reference[@"images"];
    NSArray *nativeImages = native[@"images"];
    if ([images isKindOfClass:NSArray.class]) {
        if (nativeImages.count != images.count) MLCError(errors, [NSString stringWithFormat:@"Semantic images: native=%lu reference=%lu", (unsigned long)nativeImages.count, (unsigned long)images.count]);
        for (NSUInteger i = 0; i < MIN(nativeImages.count, images.count); ++i) {
            id image = images[i];
            if (![image isKindOfClass:NSDictionary.class] || ![image[@"alt"] isKindOfClass:NSString.class]) MLCError(errors, @"Reference image alt missing");
            else MLCCompareText(nativeImages[i][@"alt"], image[@"alt"], [NSString stringWithFormat:@"images[%lu].alt", (unsigned long)i], errors);
        }
    }
    if ([sentinels isKindOfClass:NSArray.class]) for (id sentinel in sentinels) {
        if (![sentinel isKindOfClass:NSString.class] || !MLCNormalize(sentinel).length) { MLCError(errors, @"Invalid empty/non-string sentinel"); continue; }
        for (NSDictionary *snapshot in @[native, reference]) {
            NSString *text = [snapshot[@"text"] isKindOfClass:NSString.class] ? snapshot[@"text"] : @"";
            if (![MLCNormalize(text) containsString:MLCNormalize(sentinel)]) MLCError(errors, [NSString stringWithFormat:@"%@ missing sentinel: %@", snapshot == native ? @"Native" : @"Web", sentinel]);
        }
    }
}

@interface MLCWebNavigation : NSObject <WKNavigationDelegate>
@property (nonatomic, strong) XCTestExpectation *finished;
@property (nonatomic, copy) NSString *failure;
@property (nonatomic, strong) NSURL *root;
@property (nonatomic) BOOL completed;
@end

@implementation MLCWebNavigation
- (void)complete:(NSError *)error {
    if (self.completed) return;
    self.completed = YES;
    if (error) self.failure = error.description;
    [self.finished fulfill];
}
- (void)webView:(WKWebView *)webView didFinishNavigation:(WKNavigation *)navigation { [self complete:nil]; }
- (void)webView:(WKWebView *)webView didFailNavigation:(WKNavigation *)navigation withError:(NSError *)error { [self complete:error]; }
- (void)webView:(WKWebView *)webView didFailProvisionalNavigation:(WKNavigation *)navigation withError:(NSError *)error { [self complete:error]; }
- (void)webViewWebContentProcessDidTerminate:(WKWebView *)webView { [self complete:[NSError errorWithDomain:@"MarklineCorpusWeb" code:1 userInfo:@{NSLocalizedDescriptionKey: @"Web content process terminated"}]]; }
- (void)webView:(WKWebView *)webView decidePolicyForNavigationAction:(WKNavigationAction *)action decisionHandler:(void (^)(WKNavigationActionPolicy))decisionHandler {
    NSURL *url = action.request.URL;
    BOOL allowed = url.isFileURL && [[[url URLByResolvingSymlinksInPath] path] hasPrefix:[self.root.path stringByAppendingString:@"/"]];
    if (!allowed) [self complete:[NSError errorWithDomain:@"MarklineCorpusWeb" code:2 userInfo:@{NSLocalizedDescriptionKey: [NSString stringWithFormat:@"Non-fixture navigation: %@", url]}]];
    decisionHandler(allowed ? WKNavigationActionPolicyAllow : WKNavigationActionPolicyCancel);
}
@end

static id MLCJS(WKWebView *web, NSString *script, NSTimeInterval deadline, NSMutableArray<NSString *> *errors) {
    MLCRequireForeground(web.window, @"Web JavaScript entry");
    __block BOOL completed = NO;
    __block id value = nil;
    __block NSString *failure = nil;
    __block BOOL accepting = YES;
    [web evaluateJavaScript:script completionHandler:^(id result, NSError *error) {
        if (accepting) { value = result; failure = error.description; }
        completed = YES;
    }];
    BOOL finished = MLCPumpUntil(deadline, ^BOOL{ return completed || !MLCForegroundScene(web.window); });
    accepting = NO;
    MLCRequireForeground(web.window, @"Web JavaScript wait");
    if (!finished || !completed) MLCError(errors, @"Web JavaScript: timeout");
    if (failure) MLCError(errors, failure);
    return finished && completed ? value : nil;
}

static NSDictionary *MLCWebReference(MLCCorpusHost *host, NSURL *root, NSURL *html, NSTimeInterval deadline, NSMutableArray<NSString *> *errors) {
    MLCRequireForeground(host.window, @"Web reference entry");
    if (!html) return @{};
    WKWebViewConfiguration *configuration = [WKWebViewConfiguration new];
    configuration.websiteDataStore = WKWebsiteDataStore.nonPersistentDataStore;
    host.web = [[WKWebView alloc] initWithFrame:CGRectMake(0, 0, MLCWidth, MLCViewportHeight) configuration:configuration];
    host.web.opaque = YES;
    host.web.backgroundColor = UIColor.whiteColor;
    host.web.scrollView.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
    host.web.scrollView.showsVerticalScrollIndicator = NO;
    host.web.scrollView.showsHorizontalScrollIndicator = NO;
    [host.controller.view addSubview:host.web];
    [host showWeb];
    MLCWebNavigation *delegate = [MLCWebNavigation new];
    delegate.root = [root URLByResolvingSymlinksInPath];
    delegate.finished = [[XCTestExpectation alloc] initWithDescription:@"WKNavigationDelegate completion"];
    host.web.navigationDelegate = delegate;
    [host.web loadFileURL:html allowingReadAccessToURL:root];
    BOOL navigated = MLCPumpUntil(deadline, ^BOOL{ return delegate.completed || !MLCForegroundScene(host.window); });
    MLCRequireForeground(host.window, @"Web navigation wait");
    if (!navigated || !delegate.completed || delegate.failure) {
        if (!delegate.completed) MLCError(errors, @"Web navigation: timeout");
        if (delegate.failure) MLCError(errors, delegate.failure);
        host.web.navigationDelegate = nil;
        return @{};
    }
    NSDictionary *reference = nil;
    while (CACurrentMediaTime() < deadline) {
        id state = MLCJS(host.web, @"(function(){return {ready:window.referenceReady===true,reference:window.referenceReady===true&&typeof window.marklineReference==='function'?window.marklineReference():null};})()", deadline, errors);
        if (![state isKindOfClass:NSDictionary.class]) break;
        if ([state[@"ready"] boolValue] && [state[@"reference"] isKindOfClass:NSDictionary.class]) { reference = state[@"reference"]; break; }
        NSTimeInterval tick = MIN(deadline, CACurrentMediaTime() + 0.02);
        MLCPumpUntil(tick, ^BOOL{ return NO; });
    }
    if (!reference) MLCError(errors, @"referenceReady/marklineReference did not become ready");
    id inspection = MLCJS(host.web, @"(function(){const s=getComputedStyle(document.body);return {margin:[s.marginTop,s.marginRight,s.marginBottom,s.marginLeft],padding:[s.paddingTop,s.paddingRight,s.paddingBottom,s.paddingLeft],font:parseFloat(s.fontSize),line:parseFloat(s.lineHeight),width:document.body.getBoundingClientRect().width,network:performance.getEntriesByType('resource').filter(x=>/^https?:/i.test(x.name)).map(x=>x.name)};})()", deadline, errors);
    if ([inspection isKindOfClass:NSDictionary.class]) {
        for (NSString *key in @[@"margin", @"padding"]) for (NSString *value in inspection[key]) if (value.doubleValue != 0) MLCError(errors, [@"Web body nonzero " stringByAppendingString:key]);
        if (fabs([inspection[@"font"] doubleValue] - 16) > 0.01 || fabs([inspection[@"line"] doubleValue] - 21.6) > 0.1 || fabs([inspection[@"width"] doubleValue] - MLCWidth) > 0.5) MLCError(errors, [NSString stringWithFormat:@"Web reference typography/width mismatch: %@", inspection]);
        if ([inspection[@"network"] count]) MLCError(errors, [NSString stringWithFormat:@"Reference used network: %@", inspection[@"network"]]);
    }
    if (delegate.failure) MLCError(errors, delegate.failure);
    host.web.navigationDelegate = nil;
    return reference ?: @{};
}

static void MLCValidateWeb(NSDictionary *reference, NSMutableArray<NSString *> *errors) {
    for (NSString *key in @[@"width", @"height", @"tables"]) {
        id value = reference[key];
        if (![value isKindOfClass:NSNumber.class] || !std::isfinite([value doubleValue]) || [value doubleValue] < 0) MLCError(errors, [@"Invalid web geometry/count: " stringByAppendingString:key]);
    }
    if ([reference[@"width"] isKindOfClass:NSNumber.class] && fabs([reference[@"width"] doubleValue] - MLCWidth) > 0.5) MLCError(errors, @"Web reference width differs from 360");
    for (NSString *key in @[@"blocks", @"images"]) {
        if (![reference[key] isKindOfClass:NSArray.class]) { MLCError(errors, [@"Missing web array: " stringByAppendingString:key]); continue; }
        for (id item in reference[key]) {
            if (![item isKindOfClass:NSDictionary.class]) { MLCError(errors, @"Invalid web geometry record"); continue; }
            NSArray *numbers = [key isEqual:@"blocks"] ? @[@"top", @"bottom"] : @[@"width", @"height"];
            for (NSString *number in numbers) if (![item[number] isKindOfClass:NSNumber.class] || !std::isfinite([item[number] doubleValue])) MLCError(errors, [@"Non-finite web " stringByAppendingString:number]);
            if ([key isEqual:@"blocks"] && [item[@"top"] doubleValue] > [item[@"bottom"] doubleValue]) MLCError(errors, @"Web block bottom precedes top");
            if ([key isEqual:@"images"] && (![item[@"complete"] boolValue] || [item[@"width"] doubleValue] <= 0 || [item[@"height"] doubleValue] <= 0)) MLCError(errors, @"Web image incomplete or zero sized");
        }
    }
}

static void MLCCheckMounted(UIView *view, NSMutableArray<NSString *> *errors) {
    if (!MLCFiniteRect(view.frame) || !MLCFiniteRect(view.bounds)) MLCError(errors, [NSString stringWithFormat:@"Mounted %@ has invalid geometry", NSStringFromClass(view.class)]);
    if ([view isKindOfClass:UIScrollView.class]) {
        UIScrollView *scroll = (UIScrollView *)view;
        if (!std::isfinite(scroll.contentSize.width) || !std::isfinite(scroll.contentSize.height) || !std::isfinite(scroll.contentOffset.x) || !std::isfinite(scroll.contentOffset.y)) MLCError(errors, @"Mounted scroll geometry is non-finite");
    }
    for (UIView *child in view.subviews) MLCCheckMounted(child, errors);
}

static NSArray *MLCMountedContainers(MarklineView *view) {
    NSMutableArray *result = [NSMutableArray array];
    for (NSString *identifier in [view.blockContainers.allKeys sortedArrayUsingSelector:@selector(compare:)]) {
        BlockContainerView *container = view.blockContainers[identifier];
        [result addObject:@{@"id": identifier, @"x": MLCNumber(container.frame.origin.x), @"y": MLCNumber(container.frame.origin.y), @"width": MLCNumber(container.bounds.size.width), @"height": MLCNumber(container.bounds.size.height), @"contentWidth": MLCNumber(container.scrollView.contentSize.width), @"contentHeight": MLCNumber(container.scrollView.contentSize.height), @"offsetX": MLCNumber(container.scrollView.contentOffset.x)}];
    }
    return result;
}

static UIGraphicsImageRenderer *MLCViewportRenderer(void) {
    UIGraphicsImageRendererFormat *format = [UIGraphicsImageRendererFormat defaultFormat];
    format.scale = 1;
    format.opaque = YES;
    format.preferredRange = UIGraphicsImageRendererFormatRangeStandard;
    return [[UIGraphicsImageRenderer alloc] initWithSize:CGSizeMake(MLCWidth, MLCViewportHeight) format:format];
}

static UIImage *MLCWindowViewportSnapshot(MLCCorpusHost *host, UIScrollView *scroll, NSString *label, NSMutableArray<NSString *> *errors) {
    UIWindow *window = host.window;
    MLCRequireForeground(window, label);
    if (!NSThread.isMainThread || !window || window.hidden || scroll.hidden || scroll.window != window) {
        MLCError(errors, [label stringByAppendingString:@": snapshot viewport is not in a visible main-thread window"]);
        return nil;
    }
    [window layoutIfNeeded];
    [scroll layoutIfNeeded];
    // Convert the visible bounds, whose origin already includes contentOffset.
    CGRect viewport = [scroll convertRect:scroll.bounds toView:window];
    if (!MLCFiniteRect(viewport) || fabs(viewport.size.width - MLCWidth) > 0.5 || fabs(viewport.size.height - MLCViewportHeight) > 0.5 || !CGRectContainsRect(CGRectInset(window.bounds, -0.5, -0.5), viewport)) {
        MLCError(errors, [NSString stringWithFormat:@"%@: viewport %@ does not fit window %@", label, NSStringFromCGRect(viewport), NSStringFromCGRect(window.bounds)]);
        return nil;
    }
    CGRect windowRect = CGRectOffset(window.bounds, -viewport.origin.x, -viewport.origin.y);
    __block BOOL complete = NO;
    UIImage *image = [MLCViewportRenderer() imageWithActions:^(UIGraphicsImageRendererContext *context) {
        [UIColor.whiteColor setFill];
        UIRectFill(CGRectMake(0, 0, MLCWidth, MLCViewportHeight));
        UIRectClip(CGRectMake(0, 0, MLCWidth, MLCViewportHeight));
        complete = [window drawViewHierarchyInRect:windowRect afterScreenUpdates:YES];
    }];
    MLCRequireForeground(window, label);
    if (!complete) @throw [NSException exceptionWithName:MLCEnvironmentException reason:[NSString stringWithFormat:@"Environment window snapshot unavailable at %@: drawViewHierarchy returned NO; %@", label, MLCEnvironmentState(window)] userInfo:MLCEnvironmentState(window)];
    return image;
}

static UIImage *MLCViewportScaleOne(UIImage *image, NSString *label, NSMutableArray<NSString *> *errors) {
    if (!image || !image.CGImage) {
        MLCError(errors, [label stringByAppendingString:@": no viewport image"]);
        return nil;
    }
    if (fabs(image.size.width - MLCWidth) > 0.5 || fabs(image.size.height - MLCViewportHeight) > 0.5) {
        MLCError(errors, [NSString stringWithFormat:@"%@: snapshot logical size is %@, expected 360x600", label, NSStringFromCGSize(image.size)]);
        return nil;
    }
    if (image.scale == 1 && CGImageGetWidth(image.CGImage) == (size_t)MLCWidth && CGImageGetHeight(image.CGImage) == (size_t)MLCViewportHeight && image.imageOrientation == UIImageOrientationUp) return image;
    return [MLCViewportRenderer() imageWithActions:^(UIGraphicsImageRendererContext *context) {
        [UIColor.whiteColor setFill];
        UIRectFill(CGRectMake(0, 0, MLCWidth, MLCViewportHeight));
        [image drawInRect:CGRectMake(0, 0, MLCWidth, MLCViewportHeight)];
    }];
}

static NSDictionary *MLCViewportInk(UIImage *image, NSString *label, NSMutableArray<NSString *> *errors) {
    CGImageRef bitmap = image.CGImage;
    const size_t width = (size_t)MLCWidth, height = (size_t)MLCViewportHeight;
    const NSUInteger minimumInk = 32;
    if (!bitmap || image.scale != 1 || CGImageGetWidth(bitmap) != width || CGImageGetHeight(bitmap) != height) {
        MLCError(errors, [label stringByAppendingString:@": ink check requires a 360x600 scale-1 bitmap"]);
        return @{@"valid": @NO, @"nonWhitePixels": @0, @"minimumInkPixels": @(minimumInk)};
    }
    NSMutableData *pixels = [NSMutableData dataWithLength:width * height * 4];
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef context = CGBitmapContextCreate(pixels.mutableBytes, width, height, 8, width * 4, space, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    if (space) CGColorSpaceRelease(space);
    if (!context) {
        MLCError(errors, [label stringByAppendingString:@": could not create ink-check bitmap"]);
        return @{@"valid": @NO, @"nonWhitePixels": @0, @"minimumInkPixels": @(minimumInk)};
    }
    CGRect rect = CGRectMake(0, 0, width, height);
    CGContextSetRGBFillColor(context, 1, 1, 1, 1);
    CGContextFillRect(context, rect);
    CGContextDrawImage(context, rect, bitmap);
    CGContextRelease(context);
    const uint8_t *bytes = (const uint8_t *)pixels.bytes;
    NSUInteger ink = 0;
    for (size_t i = 0; i < width * height; ++i) {
        const uint8_t *pixel = bytes + i * 4;
        if (pixel[0] < 245 || pixel[1] < 245 || pixel[2] < 245) ++ink;
    }
    if (ink < minimumInk) MLCError(errors, [NSString stringWithFormat:@"%@: blank viewport, only %lu non-white pixels (minimum %lu)", label, (unsigned long)ink, (unsigned long)minimumInk]);
    return @{@"valid": @(ink >= minimumInk), @"nonWhitePixels": @(ink), @"minimumInkPixels": @(minimumInk), @"inkRatio": @((double)ink / (width * height)), @"pixelWidth": @(width), @"pixelHeight": @(height), @"scale": @1};
}

static void MLCSnapshots(MLCCorpusHost *host, MarklineView *native, BOOL web, NSURL *directory, NSTimeInterval deadline, NSMutableArray<NSString *> *errors) {
    MLCRequireForeground(host.window, @"viewport snapshots entry");
    UIScrollView *scroll = web ? host.web.scrollView : host.scroll;
    if (!scroll) { MLCError(errors, @"Snapshot scroll view missing"); return; }
    if (web) [host showWeb];
    else { host.scroll.hidden = NO; host.web.hidden = YES; }
    CGFloat maximum = MAX(0, scroll.contentSize.height - MLCViewportHeight);
    NSArray *names = @[@"top", @"middle", @"bottom"];
    NSMutableArray *positions = [NSMutableArray array];
    for (NSUInteger i = 0; i < names.count; ++i) {
        @autoreleasepool {
            CGFloat offset = maximum * (i / 2.0);
            [scroll setContentOffset:CGPointMake(0, offset) animated:NO];
            [scroll layoutIfNeeded];
            NSTimeInterval settle = MIN(deadline, CACurrentMediaTime() + 0.06);
            MLCPumpUntil(settle, ^BOOL{ return NO; });
            NSString *name = [NSString stringWithFormat:@"%@-%@.png", web ? @"web" : @"native", names[i]];
            NSURL *file = [directory URLByAppendingPathComponent:name];
            MLCRequireForeground(host.window, name);
            UIImage *image = nil;
            if (web) {
                WKSnapshotConfiguration *configuration = [WKSnapshotConfiguration new];
                configuration.rect = CGRectMake(0, 0, MLCWidth, MLCViewportHeight);
                configuration.snapshotWidth = @(MLCWidth);
                configuration.afterScreenUpdates = YES;
                __block BOOL snapshotDone = NO;
                __block UIImage *webImage = nil;
                __block NSString *failure = nil;
                __block BOOL accepting = YES;
                [host.web takeSnapshotWithConfiguration:configuration completionHandler:^(UIImage *snapshot, NSError *error) {
                    if (accepting) { webImage = snapshot; failure = error.description; }
                    snapshotDone = YES;
                }];
                BOOL captured = MLCPumpUntil(deadline, ^BOOL{ return snapshotDone || !MLCForegroundScene(host.window); });
                accepting = NO;
                MLCRequireForeground(host.window, name);
                if (!captured || !snapshotDone) MLCError(errors, [name stringByAppendingString:@": timeout"]);
                if (failure) MLCError(errors, failure);
                image = webImage;
            } else {
                image = MLCWindowViewportSnapshot(host, scroll, name, errors);
            }
            image = MLCViewportScaleOne(image, name, errors);
            NSDictionary *ink = MLCViewportInk(image, name, errors);
            MLCWritePNG(image, file, errors);
            MLCCheckMounted(scroll, errors);
            [positions addObject:@{@"position": names[i], @"ink": ink, @"offsetY": MLCNumber(scroll.contentOffset.y), @"viewportWidth": @(MLCWidth), @"viewportHeight": @(MLCViewportHeight), @"contentHeight": MLCNumber(scroll.contentSize.height), @"containers": native && !web ? MLCMountedContainers(native) : @[]}];
        }
    }
    MLCWriteJSON(positions, [directory URLByAppendingPathComponent:web ? @"web-viewports.json" : @"native-viewports.json"], errors);
}

@interface MarklineRenderCorpusXCTest : XCTestCase
@end

@implementation MarklineRenderCorpusXCTest
- (void)testStaticCorpusAgainstWebView {
    NSMutableArray *failures = [NSMutableArray array];
    MLCMain(^{
        if (!MLCWaitForForeground(failures)) return;
        NSURL *root = nil;
        NSDictionary *manifest = MLCManifest(self.class, &root, failures);
        if (!manifest) return;
        id<ImageDownloaderDelegate> previous = MarklineParam.imageDownloaderDelegate;
        MLCLocalImageLoader *loader = MLCInstallImages(root, failures);
        NSURL *output = [MLCOutputRoot() URLByAppendingPathComponent:@"static" isDirectory:YES];
        MLCMakeDirectory(output, failures);
        NSLog(@"Markline static corpus output: %@", output.path);
        NSMutableArray *summary = [NSMutableArray array];
        @try {
            NSUInteger index = 0;
            for (id item in manifest[@"cases"]) {
                @autoreleasepool {
                    NSDictionary *entry = [item isKindOfClass:NSDictionary.class] ? item : @{};
                    NSMutableArray *errors = [NSMutableArray array];
                    NSString *identifier = MLCCaseID(entry, index++, errors);
                    NSURL *directory = [output URLByAppendingPathComponent:identifier isDirectory:YES];
                    MLCMakeDirectory(directory, errors);
                    NSTimeInterval started = CACurrentMediaTime();
                    NSTimeInterval deadline = started + MLCCaseTimeout;
                    MLCCorpusHost *host = [MLCCorpusHost new];
                    NSMutableDictionary *native = nil;
                    NSMutableDictionary *web = [NSMutableDictionary dictionary];
                    [loader.errors removeAllObjects];
                    try {
                        @try {
                            NSString *source = MLCSource(entry, root, errors);
                            MarklineDocument *document = source ? MLCBuild(source, deadline, errors) : nil;
                            native = MLCNative(document, identifier, errors);
                            if (source && ![native[@"sourceSha256"] isEqual:MLCSHA([source dataUsingEncoding:NSUTF8StringEncoding])]) MLCError(errors, @"Native sourceSHA256 differs from input bytes");
                            [host open];
                            MarklineView *view = document ? [[MarklineView alloc] initWithDocument:document] : nil;
                            if (!view) MLCError(errors, @"Native view construction failed");
                            else {
                                [host mount:view height:document.height];
                                if (!view.window || ![view.superview isKindOfClass:UIScrollView.class]) MLCError(errors, @"Native view is not mounted in a visible scroll/window");
                                MLCSnapshots(host, view, NO, directory, deadline, errors);
                                if (view.document != document.document) MLCError(errors, @"Unexpected native publication replacement during snapshots");
                                if (view.blockContainers.count != [native[@"containers"] count]) MLCError(errors, @"Mounted container count differs from publication");
                            }
                            NSDictionary *reference = MLCWebReference(host, root, MLCChild(root, entry[@"html"], errors), deadline, errors);
                            [web addEntriesFromDictionary:reference];
                            web[@"id"] = identifier;
                            web[@"sourceSha256"] = source ? MLCSHA([source dataUsingEncoding:NSUTF8StringEncoding]) : @"";
                            MLCValidateWeb(reference, errors);
                            MLCCompare(native, reference, entry[@"sentinels"], errors);
                            if (host.web) MLCSnapshots(host, nil, YES, directory, deadline, errors);
                        } @catch (NSException *exception) { host.environmentFailure = host.environmentFailure || [exception.name isEqualToString:MLCEnvironmentException]; MLCError(errors, exception.description); }
                    } catch (const std::exception& exception) { MLCError(errors, MLCString(exception.what())); }
                    catch (...) { MLCError(errors, @"Unknown C++ case exception"); }
                    [host close];
                    [errors addObjectsFromArray:loader.errors];
                    if (!native) native = MLCNative(nil, identifier, errors);
                    native[@"errors"] = errors.copy;
                    web[@"errors"] = errors.copy;
                    MLCWriteJSON(native, [directory URLByAppendingPathComponent:@"native.json"], errors);
                    MLCWriteJSON(web, [directory URLByAppendingPathComponent:@"web.json"], errors);
                    [summary addObject:@{@"id": identifier, @"duration": @(CACurrentMediaTime() - started), @"environmentFailure": @(host.environmentFailure), @"errors": errors.copy}];
                    for (NSString *error in errors) [failures addObject:[NSString stringWithFormat:@"%@: %@", identifier, error]];
                    NSLog(@"Markline static %@: %lu errors", identifier, (unsigned long)errors.count);
                    if (host.environmentFailure) break;
                }
            }
            MLCWriteJSON(@{@"schemaVersion": @1, @"cases": summary, @"errors": failures.copy}, [output URLByAppendingPathComponent:@"summary.json"], failures);
        } @finally { MarklineParam.imageDownloaderDelegate = previous; }
    });
    XCTAssertEqual(failures.count, 0u, @"Static corpus failures (%lu):\n%@", (unsigned long)failures.count, [failures componentsJoinedByString:@"\n"]);
}
@end

// MARKLINE_STREAM_APPENDIX_BEGIN: the static checkpoint above is byte-for-byte unchanged.

typedef NS_ENUM(NSUInteger, MLCStreamOperation) { MLCStreamAppend, MLCStreamReplace, MLCStreamFinish };

static NSUInteger MLCStreamChunkEnd(NSString *source, NSUInteger start, NSUInteger length) {
    NSUInteger end = start + MIN(length, source.length - start);
    if (end > start && end < source.length && CFStringIsSurrogateHighCharacter([source characterAtIndex:end - 1]) && CFStringIsSurrogateLowCharacter([source characterAtIndex:end])) --end;
    return end;
}

static NSDictionary *MLCStreamProfile(MarklineStreamProfile *profile) {
    if (!profile) return @{};
    NSMutableDictionary *result = [@{@"parseMode": @(profile.parseMode), @"inputBytes": @(profile.inputBytes), @"parsedBytes": @(profile.parsedBytes), @"blockCount": @(profile.blockCount), @"reusedASTBlockCount": @(profile.reusedASTBlockCount), @"reusedRenderObjectBlockCount": @(profile.reusedRenderObjectBlockCount), @"renderObjectReuseEnabled": @(profile.renderObjectReuseEnabled), @"fallbackReason": profile.fallbackReason ?: @"", @"buildMetrics": profile.buildMetrics ?: @{}} mutableCopy];
    NSArray *timings = @[@"reuseCheckDuration", @"cloneDuration", @"renderObjectBuildDuration", @"measureLayoutDuration", @"layoutSetupDuration", @"measureDuration", @"placementDuration", @"nodeIdentityDuration", @"fragmentProjectionDuration", @"interactionIndexDuration", @"publicationDuration", @"parseDuration", @"parserDuration", @"astCloneDuration", @"snapshotDuration", @"layoutDuration", @"prepareDuration", @"baselineCommitDuration", @"totalDuration"];
    for (NSString *key in timings) result[key] = MLCNumber([[profile valueForKey:key] doubleValue]);
    return result;
}

static MarklineStreamUpdate *MLCStreamSubmit(MarklineStream *stream, MLCStreamOperation operation, NSString *text, NSTimeInterval deadline, NSMutableDictionary *record, NSMutableArray<NSString *> *errors) {
    XCTestExpectation *done = [[XCTestExpectation alloc] initWithDescription:@"background stream request/main callback"];
    NSTimeInterval started = CACurrentMediaTime();
    __block MarklineStreamUpdate *result = nil;
    __block BOOL returned = NO, received = NO, fulfilled = NO, accepting = YES;
    __block uint64_t queued = 0;
    __block NSString *failure = nil;
    void (^finish)(void) = ^{
        if (returned && received && !fulfilled) { fulfilled = YES; [done fulfill]; }
    };
    MarklineStreamCompletion completion = ^(MarklineStreamUpdate *update) {
        BOOL onMain = NSThread.isMainThread;
        dispatch_async(dispatch_get_main_queue(), ^{
            if (!received) {
                received = YES;
                if (accepting) {
                    result = update;
                    record[@"callbackOnMain"] = @(onMain);
                    if (!onMain) MLCError(errors, @"Stream callback did not arrive on main");
                }
            } else if (accepting) MLCError(errors, @"Stream callback delivered more than once");
            finish();
        });
    };
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        @autoreleasepool {
            uint64_t revision = 0;
            NSString *exceptionText = nil;
            BOOL submittedOnMain = NSThread.isMainThread;
            try {
                @try {
                    switch (operation) {
                        case MLCStreamAppend: revision = [stream appendChunk:text completion:completion]; break;
                        case MLCStreamReplace: revision = [stream replaceContent:text completion:completion]; break;
                        case MLCStreamFinish: revision = [stream finishWithCompletion:completion]; break;
                    }
                } @catch (NSException *exception) { exceptionText = exception.description; }
            } catch (const std::exception& exception) { exceptionText = MLCString(exception.what()); }
            catch (...) { exceptionText = @"Unknown C++ stream request exception"; }
            dispatch_async(dispatch_get_main_queue(), ^{
                queued = revision;
                returned = YES;
                if (accepting) {
                    record[@"submittedOnMain"] = @(submittedOnMain);
                    record[@"queuedRevision"] = @(revision);
                    failure = exceptionText;
                }
                if (exceptionText) received = YES;
                finish();
            });
        }
    });
    BOOL completed = MLCWait(done, deadline, @"Stream request/callback", errors);
    accepting = NO;
    record[@"operation"] = operation == MLCStreamFinish ? @"finish" : (operation == MLCStreamReplace ? @"replace" : @"append");
    record[@"wallDuration"] = @(CACurrentMediaTime() - started);
    if (failure) MLCError(errors, failure);
    if (!completed) return nil;
    if (!queued) MLCError(errors, @"Stream rejected an authorized request with revision=0");
    if (!result) { MLCError(errors, @"Stream callback returned no update"); return nil; }
    record[@"revision"] = @(result.revision);
    record[@"status"] = @(result.status);
    record[@"final"] = @(result.isFinal);
    record[@"profile"] = MLCStreamProfile(result.profile);
    if (result.revision != queued) MLCError(errors, @"Stream callback revision differs from queued revision");
    if (!result.isPublished || !result.document) MLCError(errors, [NSString stringWithFormat:@"Sequential stream request was not published: status=%lu revision=%llu", (unsigned long)result.status, (unsigned long long)result.revision]);
    if (result.isFinal != (operation == MLCStreamFinish)) MLCError(errors, @"Stream final flag does not match operation");
    return result;
}

@interface MLCStreamObservedPlaybackView : MarklinePlaybackView
@property (nonatomic) NSUInteger showAllInvocationCount;
@end

@implementation MLCStreamObservedPlaybackView
- (void)showAll {
    ++self.showAllInvocationCount;
    [super showAll];
}
@end

@interface MLCStreamHost : MLCCorpusHost <UIScrollViewDelegate>
@property (nonatomic, strong) MLCStreamObservedPlaybackView *playback;
@property (nonatomic, strong) NSMutableArray<NSString *> *errors;
@property (nonatomic, strong) NSMutableArray<NSDictionary *> *trace;
@property (nonatomic, strong) NSMutableArray<NSDictionary *> *events;
@property (nonatomic) NSTimeInterval started;
@property (nonatomic) uint64_t revision;
@property (nonatomic) CGFloat lastHeight;
@property (nonatomic) BOOL checkAppendHeight;
@property (nonatomic) BOOL following;
@property (nonatomic) BOOL reading;
@property (nonatomic) BOOL anchorActive;
@property (nonatomic) CGFloat readerAnchor;
@property (nonatomic) NSUInteger readerChecks;
@property (nonatomic) NSUInteger manualReadRevisionCount;
@property (nonatomic) NSUInteger frameAdvances;
@property (nonatomic) NSUInteger completionCount;
@property (nonatomic) NSUInteger observedShowAllCount;
- (void)startWithErrors:(NSMutableArray<NSString *> *)errors;
- (void)sample:(NSString *)reason;
- (BOOL)accept:(MarklineStreamUpdate *)update replacing:(BOOL)replacing;
- (void)frameStep:(NSTimeInterval)elapsed;
- (void)readEarlier;
- (void)returnToLatest;
- (void)resetEpoch;
- (void)checkReaderAnchor;
@end

@implementation MLCStreamHost
- (void)startWithErrors:(NSMutableArray<NSString *> *)errors {
    self.errors = errors;
    self.trace = [NSMutableArray array];
    self.events = [NSMutableArray array];
    self.started = CACurrentMediaTime();
    self.following = YES;
    self.checkAppendHeight = YES;
    [super open];
    self.scroll.delegate = self;
    self.playback = [[MLCStreamObservedPlaybackView alloc] initWithFrame:CGRectMake(0, 0, MLCWidth, 1)];
    self.playback.playbackEnabled = YES;
    self.playback.playbackRate = 10000;
    [super mount:self.playback height:1];
    __weak MLCStreamHost *weakSelf = self;
    self.playback.playbackChangeHandler = ^(BOOL playing, CGFloat height) {
        MLCStreamHost *host = weakSelf;
        if (!host) return;
        if (!NSThread.isMainThread) { dispatch_async(dispatch_get_main_queue(), ^{ MLCError(host.errors, @"Playback height callback was not on main"); }); return; }
        [host sample:@"height-callback"];
    };
    self.playback.playbackCompletionHandler = ^{
        MLCStreamHost *host = weakSelf;
        if (!host) return;
        ++host.completionCount;
        [host sample:@"playback-completion"];
    };
}
- (void)checkReaderAnchor {
    if (!self.anchorActive) return;
    ++self.readerChecks;
    if (fabs(self.scroll.contentOffset.y - self.readerAnchor) > 0.5) {
        MLCError(self.errors, [NSString stringWithFormat:@"Manual reader pulled from %.3f to %.3f at revision=%llu", self.readerAnchor, self.scroll.contentOffset.y, (unsigned long long)self.revision]);
        self.anchorActive = NO;
    }
}
- (void)sample:(NSString *)reason {
    CGFloat height = self.playback.displayHeight;
    if (!std::isfinite(height) || height < 0) { MLCError(self.errors, @"Playback displayHeight is non-finite/negative"); return; }
    if (self.playback.showAllInvocationCount > self.observedShowAllCount) {
        self.observedShowAllCount = self.playback.showAllInvocationCount;
        MLCError(self.errors, [NSString stringWithFormat:@"Production playback invoked showAll at revision=%llu (%@); reduceMotion=%d", (unsigned long long)self.revision, reason, UIAccessibilityIsReduceMotionEnabled()]);
    }
    if (self.checkAppendHeight && height + 0.01 < self.lastHeight) MLCError(self.errors, [NSString stringWithFormat:@"displayHeight regressed %.3f -> %.3f at append revision=%llu (%@)", self.lastHeight, height, (unsigned long long)self.revision, reason]);
    self.lastHeight = height;
    self.playback.frame = CGRectMake(0, 0, MLCWidth, MAX(1, height));
    self.scroll.contentSize = CGSizeMake(MLCWidth, MAX(MLCViewportHeight, height));
    [self.playback setNeedsLayout];
    [self.playback layoutIfNeeded];
    [self checkReaderAnchor];
    [self.trace addObject:@{@"event": reason, @"elapsed": @(CACurrentMediaTime() - self.started), @"revision": @(self.revision), @"displayHeight": @(height), @"offsetY": MLCNumber(self.scroll.contentOffset.y), @"contentHeight": MLCNumber(self.scroll.contentSize.height), @"following": @(self.following), @"reading": @(self.reading), @"playing": @(self.playback.isPlaying), @"complete": @(self.playback.isPlaybackComplete)}];
}
- (BOOL)accept:(MarklineStreamUpdate *)update replacing:(BOOL)replacing {
    if (!update.isPublished || !update.document) { MLCError(self.errors, @"Cannot mount unpublished stream update"); return NO; }
    self.revision = update.revision;
    if (replacing) [self resetEpoch];
    BOOL accepted = [self.playback applyStreamUpdate:update replacingContent:replacing];
    if (!accepted) MLCError(self.errors, [NSString stringWithFormat:@"Playback rejected published revision=%llu", (unsigned long long)update.revision]);
    [self sample:replacing ? @"replace" : (update.isFinal ? @"finish" : @"append")];
    if (replacing) self.checkAppendHeight = YES;
    if (self.anchorActive) ++self.manualReadRevisionCount;
    MLCCheckMounted(self.scroll, self.errors);
    if (!self.playback.window || self.playback.superview != self.scroll || self.playback.contentView.superview != self.playback) MLCError(self.errors, @"Playback/content view is not actually mounted in scroll/window");
    return accepted;
}
- (void)frameStep:(NSTimeInterval)elapsed {
    if (!std::isfinite(elapsed) || elapsed <= 0 || elapsed > 0.05) { MLCError(self.errors, @"Harness advancePlayback step is outside (0, 0.05]"); return; }
    [self.playback advancePlayback:elapsed];
    ++self.frameAdvances;
    [self sample:@"frame"];
    if (self.following && !self.reading) {
        CGFloat target = MAX(0, self.scroll.contentSize.height - MLCViewportHeight);
        CGFloat distance = target - self.scroll.contentOffset.y;
        CGFloat next = fabs(distance) <= 0.5 ? target : self.scroll.contentOffset.y + distance * (1 - std::exp(-14 * elapsed));
        [self.scroll setContentOffset:CGPointMake(0, MAX(0, MIN(target, next))) animated:NO];
    }
    [self checkReaderAnchor];
}
- (void)scrollViewWillBeginDragging:(UIScrollView *)scrollView {
    self.following = NO;
    self.reading = YES;
    self.anchorActive = NO;
}
- (void)scrollViewDidEndDragging:(UIScrollView *)scrollView willDecelerate:(BOOL)decelerate {
    if (decelerate) return;
    [self scrollViewDidEndDecelerating:scrollView];
}
- (void)scrollViewDidEndDecelerating:(UIScrollView *)scrollView {
    self.reading = NO;
    CGFloat maximum = MAX(0, scrollView.contentSize.height - MLCViewportHeight);
    self.following = maximum - scrollView.contentOffset.y <= 24;
    self.anchorActive = !self.following;
    self.readerAnchor = scrollView.contentOffset.y;
}
- (void)readEarlier {
    CGFloat maximum = MAX(0, self.scroll.contentSize.height - MLCViewportHeight);
    if (maximum < 120) return;
    [self scrollViewWillBeginDragging:self.scroll];
    [self.scroll setContentOffset:CGPointMake(0, maximum * 0.25) animated:NO];
    [self scrollViewDidEndDragging:self.scroll willDecelerate:NO];
    [self.events addObject:@{@"event": @"manual-read-begin", @"revision": @(self.revision), @"anchorY": @(self.readerAnchor)}];
    if (self.following || !self.anchorActive) MLCError(self.errors, @"Host did not suspend following for manual reading");
}
- (void)returnToLatest {
    [self scrollViewWillBeginDragging:self.scroll];
    CGFloat maximum = MAX(0, self.scroll.contentSize.height - MLCViewportHeight);
    [self.scroll setContentOffset:CGPointMake(0, MAX(0, maximum - 10)) animated:NO];
    [self scrollViewDidEndDragging:self.scroll willDecelerate:NO];
    [self.events addObject:@{@"event": @"manual-read-end", @"revision": @(self.revision), @"readerChecks": @(self.readerChecks), @"appendRevisionsHeld": @(self.manualReadRevisionCount)}];
    if (!self.following || self.anchorActive) MLCError(self.errors, @"Host did not resume following near the bottom");
}
- (void)resetEpoch {
    self.checkAppendHeight = NO;
    self.lastHeight = 0;
    self.anchorActive = NO;
    self.reading = NO;
    self.following = YES;
    [self.scroll setContentOffset:CGPointZero animated:NO];
}
- (void)close {
    self.scroll.delegate = nil;
    self.playback.playbackChangeHandler = nil;
    self.playback.playbackCompletionHandler = nil;
    [self.playback releaseContent];
    self.playback = nil;
    [super close];
}
@end

static BOOL MLCStreamStep(MLCStreamHost *host, NSTimeInterval deadline, NSMutableArray<NSString *> *errors) {
    MLCRequireForeground(host.window, @"stream frame entry");
    if (CACurrentMediaTime() >= deadline) { MLCError(errors, @"Stream case exceeded 90-second deadline"); return NO; }
    NSUInteger count = errors.count;
    NSTimeInterval tick = MIN(deadline, CACurrentMediaTime() + 1.0 / 60.0);
    MLCPumpUntil(tick, ^BOOL{ return errors.count != count || !MLCForegroundScene(host.window); });
    MLCRequireForeground(host.window, @"stream frame wait");
    if (errors.count != count) return NO;
    if (CACurrentMediaTime() >= deadline) { MLCError(errors, @"Stream case exceeded 90-second deadline"); return NO; }
    [host frameStep:1.0 / 60.0];
    return errors.count == count;
}

static BOOL MLCStreamDrain(MLCStreamHost *host, NSTimeInterval deadline, NSMutableArray<NSString *> *errors) {
    while (!host.playback.isPlaybackComplete) if (!MLCStreamStep(host, deadline, errors)) return NO;
    [host sample:@"drained"];
    return YES;
}

static void MLCStreamCompareFinal(MarklineDocument *full, MarklineStreamUpdate *final, MLCStreamHost *host, NSString *source, NSString *identifier, NSArray *sentinels, NSMutableDictionary *report, NSMutableArray<NSString *> *errors) {
    if (!full || !final.isPublished || !final.isFinal || !final.document) { MLCError(errors, @"Missing full/final document for semantic comparison"); return; }
    NSMutableDictionary *expected = MLCNative(full, identifier, errors);
    NSMutableDictionary *actual = MLCNative(final.document, identifier, errors);
    report[@"full"] = expected;
    report[@"native"] = actual;
    NSString *sha = MLCSHA([source dataUsingEncoding:NSUTF8StringEncoding]);
    if (![actual[@"sourceSha256"] isEqual:sha] || ![expected[@"sourceSha256"] isEqual:sha]) MLCError(errors, @"Full/stream sourceSHA256 differs from fixture");
    for (NSString *key in @[@"text", @"headings", @"codes", @"links", @"tasks"]) {
        if (![actual[key] isEqual:expected[key]]) {
            MLCError(errors, [NSString stringWithFormat:@"Final stream %@ differs from full publication (exact semantic comparison)", key]);
            if ([key isEqual:@"text"]) MLCCompareText(actual[key], expected[key], @"Stream vs full text", errors);
        }
    }
    NSArray *expectedImages = expected[@"images"], *actualImages = actual[@"images"];
    if (expectedImages.count != actualImages.count) MLCError(errors, @"Final stream semantic image count differs from full");
    for (NSUInteger i = 0; i < MIN(expectedImages.count, actualImages.count); ++i) {
        for (NSString *key in @[@"alt", @"url"]) if (![expectedImages[i][key] isEqual:actualImages[i][key]]) MLCError(errors, [NSString stringWithFormat:@"Stream image %lu %@ differs from full", (unsigned long)i, key]);
    }
    NSString *end = [sentinels isKindOfClass:NSArray.class] && [sentinels.lastObject isKindOfClass:NSString.class] ? sentinels.lastObject : nil;
    if (!end.length) MLCError(errors, @"Corpus case lacks an end sentinel");
    else {
        for (id sentinel in sentinels) {
            if (![sentinel isKindOfClass:NSString.class]) { MLCError(errors, @"Non-string stream sentinel"); continue; }
            if (![MLCNormalize(full.rawContent) containsString:MLCNormalize(sentinel)] || ![MLCNormalize(final.document.rawContent) containsString:MLCNormalize(sentinel)]) MLCError(errors, [@"Full/final stream missing sentinel: " stringByAppendingString:sentinel]);
        }
        report[@"endSentinel"] = end;
        report[@"endSentinelPresent"] = @([MLCNormalize(final.document.rawContent) containsString:MLCNormalize(end)]);
    }
    if (!host.playback.isPlaybackComplete || host.playback.isPlaying) MLCError(errors, @"Final publication has not finished playback");
    if (host.playback.contentView.document != final.document.document) MLCError(errors, @"Mounted playback publication is not the final stream publication");
    if (host.playback.contentView.document && ![MLCString(host.playback.contentView.document->getRawContent()) isEqual:full.rawContent]) MLCError(errors, @"Mounted final text differs from full");
    if (host.playback.contentView.layer.mask || host.playback.contentView.accessibilityElementsHidden) MLCError(errors, @"Completed playback retained reveal clipping/hidden accessibility");
    if (fabs(host.playback.displayHeight - final.document.height) > 0.5) MLCError(errors, @"Completed playback displayHeight differs from final document");
    if (host.completionCount != 1) MLCError(errors, [NSString stringWithFormat:@"Expected one final playback completion, got %lu", (unsigned long)host.completionCount]);
    MLCCheckMounted(host.scroll, errors);
}

static BOOL MLCStreamVisualSample(MLCStreamHost *host, NSString *name, NSURL *directory, NSUInteger offset, NSUInteger sourceLength, NSMutableArray *screenshots, NSMutableArray<NSString *> *errors) {
    NSUInteger previousErrors = errors.count;
    NSDictionary *ink = @{@"valid": @NO};
    BOOL written = NO;
    @try {
        if (!std::isfinite(host.playback.displayHeight) || host.playback.displayHeight <= 0) MLCError(errors, [name stringByAppendingString:@": no revealed content"]);
        UIImage *image = MLCWindowViewportSnapshot(host, host.scroll, name, errors);
        image = MLCViewportScaleOne(image, name, errors);
        ink = MLCViewportInk(image, name, errors);
        NSUInteger beforeWrite = errors.count;
        MLCWritePNG(image, [directory URLByAppendingPathComponent:name], errors);
        written = image != nil && errors.count == beforeWrite;
    } @catch (NSException *exception) { host.environmentFailure = host.environmentFailure || [exception.name isEqualToString:MLCEnvironmentException]; MLCError(errors, [NSString stringWithFormat:@"%@: %@", name, exception.description]); }
    BOOL valid = written && [ink[@"valid"] boolValue] && errors.count == previousErrors;
    [screenshots addObject:@{@"file": name, @"written": @(written), @"valid": @(valid), @"ink": ink, @"revision": @(host.revision), @"consumedUTF16": @(offset), @"sourceUTF16Length": @(sourceLength), @"displayHeight": MLCNumber(host.playback.displayHeight), @"offsetY": MLCNumber(host.scroll.contentOffset.y), @"following": @(host.following), @"playing": @(host.playback.isPlaying), @"paused": @(host.playback.playbackPaused), @"complete": @(host.playback.isPlaybackComplete), @"errors": [errors subarrayWithRange:NSMakeRange(previousErrors, errors.count - previousErrors)]}];
    return valid;
}

static NSDictionary *MLCStreamCase(NSDictionary *entry, NSUInteger index, NSUInteger round, NSUInteger chunkSize, NSURL *root, NSURL *output, MLCLocalImageLoader *loader) {
    NSMutableArray<NSString *> *errors = [NSMutableArray array];
    NSString *identifier = MLCCaseID(entry, index, errors);
    NSURL *directory = [output URLByAppendingPathComponent:[NSString stringWithFormat:@"round-%02lu/chunk-%lu/%@", (unsigned long)round, (unsigned long)chunkSize, identifier] isDirectory:YES];
    MLCMakeDirectory(directory, errors);
    NSTimeInterval started = CACurrentMediaTime(), deadline = started + MLCCaseTimeout;
    NSMutableArray *screenshots = [NSMutableArray array];
    NSMutableDictionary *report = [@{@"schemaVersion": @1, @"id": identifier, @"round": @(round), @"chunkUTF16": @(chunkSize), @"timeoutSeconds": @(MLCCaseTimeout), @"playbackRate": @10000, @"maxFrameAdvanceSeconds": @0.05, @"harnessCallsShowAll": @NO, @"reduceMotion": @(UIAccessibilityIsReduceMotionEnabled()), @"screenshots": screenshots, @"screenshotPolicy": @"Current viewport at halfway input, completed latest viewport, and failure diagnostics; blank captures fail."} mutableCopy];
    NSMutableArray *profiles = [NSMutableArray array];
    MLCStreamHost *host = [MLCStreamHost new];
    MarklineStream *stream = nil;
    MarklineStreamUpdate *final = nil;
    NSUInteger offset = 0, sourceLength = 0;
    BOOL middleCaptured = NO, finalCaptured = NO;
    BOOL manualReadStarted = NO, manualReadResumed = NO;
    [loader.errors removeAllObjects];
    try {
        @try {
            NSString *source = MLCSource(entry, root, errors);
            sourceLength = source.length;
            MarklineDocument *full = source && !errors.count ? MLCBuild(source, deadline, errors) : nil;
            if (full && !errors.count) {
                report[@"sourceSha256"] = MLCSHA([source dataUsingEncoding:NSUTF8StringEncoding]);
                report[@"sourceUTF16Length"] = @(source.length);
                [host startWithErrors:errors];
                stream = [[MarklineStream alloc] initWithParam:MLCParam(@"")];
                while (offset < source.length && !errors.count) {
                    NSUInteger end = MLCStreamChunkEnd(source, offset, chunkSize);
                    if (end <= offset) { MLCError(errors, @"Surrogate-safe chunker made no progress"); break; }
                    NSString *chunk = [source substringWithRange:NSMakeRange(offset, end - offset)];
                    NSMutableDictionary *profile = [@{@"startUTF16": @(offset), @"endUTF16": @(end), @"chunkUTF16": @(end - offset), @"surrogateBoundaryAdjusted": @(end != offset + MIN(chunkSize, source.length - offset)), @"boundaryBeforeCombiningMark": @(end < source.length && [NSCharacterSet.nonBaseCharacterSet characterIsMember:[source characterAtIndex:end]]), @"boundaryAtZWJ": @((end > 0 && [source characterAtIndex:end - 1] == 0x200D) || (end < source.length && [source characterAtIndex:end] == 0x200D))} mutableCopy];
                    MarklineStreamUpdate *update = MLCStreamSubmit(stream, MLCStreamAppend, chunk, deadline, profile, errors);
                    [profiles addObject:profile];
                    if (errors.count || ![host accept:update replacing:NO]) break;
                    offset = end;
                    if (errors.count) break;
                    if (!MLCStreamStep(host, deadline, errors)) break;
                    if (!middleCaptured && offset >= (source.length + 1) / 2 && host.playback.displayHeight > 0) {
                        middleCaptured = MLCStreamVisualSample(host, @"stream-middle.png", directory, offset, source.length, screenshots, errors);
                        if (errors.count) break;
                    }
                    if (!manualReadStarted && offset < source.length && host.scroll.contentSize.height > MLCViewportHeight + 120) {
                        [host readEarlier];
                        manualReadStarted = host.anchorActive;
                    }
                    if (manualReadStarted && !manualReadResumed && host.manualReadRevisionCount >= 3 && offset >= source.length * 0.8) {
                        [host returnToLatest];
                        manualReadResumed = YES;
                    }
                    if (loader.errors.count) { [errors addObjectsFromArray:loader.errors]; [loader.errors removeAllObjects]; }
                }
                if (!errors.count && offset == source.length) {
                    NSMutableDictionary *profile = [NSMutableDictionary dictionary];
                    final = MLCStreamSubmit(stream, MLCStreamFinish, nil, deadline, profile, errors);
                    [profiles addObject:profile];
                    if (!errors.count && [host accept:final replacing:NO]) {
                        if (MLCStreamDrain(host, deadline, errors)) {
                            if (!errors.count) {
                                [host returnToLatest];
                                if (manualReadStarted) manualReadResumed = YES;
                                for (NSUInteger frame = 0; frame < 4 && !errors.count; ++frame) if (!MLCStreamStep(host, deadline, errors)) break;
                                if (!errors.count) finalCaptured = MLCStreamVisualSample(host, @"stream-final.png", directory, offset, source.length, screenshots, errors);
                            }
                            MLCStreamCompareFinal(full, final, host, source, identifier, entry[@"sentinels"], report, errors);
                        }
                    }
                    if (![stream.content isEqual:source] || !stream.isClosed) MLCError(errors, @"Finished stream content/closed state differs from input");
                }
                if (manualReadStarted && !manualReadResumed && !errors.count) { [host returnToLatest]; manualReadResumed = YES; }
            }
        } @catch (NSException *exception) { host.environmentFailure = host.environmentFailure || [exception.name isEqualToString:MLCEnvironmentException]; MLCError(errors, exception.description); }
    } catch (const std::exception& exception) { MLCError(errors, MLCString(exception.what())); }
    catch (...) { MLCError(errors, @"Unknown C++ stream case exception"); }
    [stream cancel];
    [errors addObjectsFromArray:loader.errors];
    if (!host.environmentFailure && !middleCaptured) MLCError(errors, @"Missing a valid stream-middle.png after halfway input");
    if (!host.environmentFailure && !finalCaptured) MLCError(errors, @"Missing a valid stream-final.png after playback completion");
    if (errors.count && !host.environmentFailure) {
        host.playback.playbackPaused = YES;
        MLCStreamVisualSample(host, @"error.png", directory, offset, sourceLength, screenshots, errors);
    }
    report[@"middleSnapshotValid"] = @(middleCaptured);
    report[@"finalSnapshotValid"] = @(finalCaptured);
    report[@"consumedUTF16"] = @(offset);
    report[@"duration"] = @(CACurrentMediaTime() - started);
    report[@"finalRevision"] = @(final.revision);
    report[@"frameAdvances"] = @(host.frameAdvances);
    report[@"showAllInvocationCount"] = @(host.playback.showAllInvocationCount);
    report[@"completionCount"] = @(host.completionCount);
    report[@"manualReading"] = @{@"exercised": @(manualReadStarted), @"resumed": @(manualReadResumed), @"readerChecks": @(host.readerChecks), @"appendRevisionsHeld": @(host.manualReadRevisionCount), @"reason": manualReadStarted ? @"" : @"Content did not exceed viewport early enough; mandatory coverage is in lifecycle scenario."};
    report[@"events"] = host.events ?: @[];
    report[@"environmentFailure"] = @(host.environmentFailure);
    if ([report[@"native"] isKindOfClass:NSMutableDictionary.class]) report[@"native"][@"errors"] = errors.copy;
    if ([report[@"full"] isKindOfClass:NSMutableDictionary.class]) report[@"full"][@"errors"] = errors.copy;
    [host close];
    MLCWriteJSON(profiles, [directory URLByAppendingPathComponent:@"profiles.json"], errors);
    MLCWriteJSON(host.trace ?: @[], [directory URLByAppendingPathComponent:@"heights.json"], errors);
    if (report[@"native"]) MLCWriteJSON(report[@"native"], [directory URLByAppendingPathComponent:@"native.json"], errors);
    if (report[@"full"]) MLCWriteJSON(report[@"full"], [directory URLByAppendingPathComponent:@"full.json"], errors);
    [report removeObjectForKey:@"native"];
    [report removeObjectForKey:@"full"];
    report[@"errors"] = errors.copy;
    report[@"passed"] = @(!errors.count);
    MLCWriteJSON(report, [directory URLByAppendingPathComponent:@"run.json"], errors);
    report[@"errors"] = errors.copy;
    report[@"passed"] = @(!errors.count);
    return report;
}

static MarklineStreamUpdate *MLCStreamCancelPending(MarklineStream *stream, NSTimeInterval deadline, NSMutableDictionary *record, NSMutableArray<NSString *> *errors) {
    XCTestExpectation *cancelDone = [[XCTestExpectation alloc] initWithDescription:@"background cancellation/rejection"];
    XCTestExpectation *callbackDone = [[XCTestExpectation alloc] initWithDescription:@"cancelled revision main callback"];
    __block MarklineStreamUpdate *cancelled = nil;
    __block BOOL accepting = YES, delivered = NO;
    void (^deliver)(MarklineStreamUpdate *, BOOL) = ^(MarklineStreamUpdate *update, BOOL onMain) {
        if (delivered) return;
        delivered = YES;
        if (accepting) {
            cancelled = update;
            record[@"callbackOnMain"] = @(onMain);
            record[@"cancelledStatus"] = update ? @(update.status) : (id)NSNull.null;
            record[@"cancelledRevision"] = @(update.revision);
            if (!onMain) MLCError(errors, @"Cancelled stream callback did not arrive on main");
        }
        [callbackDone fulfill];
    };
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        @autoreleasepool {
            uint64_t queued = 0, appendAfter = 0, replaceAfter = 0, finishAfter = 0;
            NSString *failure = nil;
            try {
                @try {
                    // Hold the same recursive monitor as submission so cancellation precedes worker pickup.
                    @synchronized (stream) {
                        queued = [stream appendChunk:@"\n\nPending work must not replace the next session.\n\n" completion:^(MarklineStreamUpdate *update) {
                            BOOL onMain = NSThread.isMainThread;
                            dispatch_async(dispatch_get_main_queue(), ^{ deliver(update, onMain); });
                        }];
                        [stream cancel];
                        appendAfter = [stream appendChunk:@"rejected" completion:nil];
                        replaceAfter = [stream replaceContent:@"rejected replacement" completion:nil];
                        finishAfter = [stream finishWithCompletion:nil];
                    }
                } @catch (NSException *exception) { failure = exception.description; }
            } catch (const std::exception& exception) { failure = MLCString(exception.what()); }
            catch (...) { failure = @"Unknown C++ cancellation exception"; }
            dispatch_async(dispatch_get_main_queue(), ^{
                if (accepting) {
                    record[@"queuedRevision"] = @(queued);
                    record[@"appendAfterCancel"] = @(appendAfter);
                    record[@"replaceAfterCancel"] = @(replaceAfter);
                    record[@"finishAfterCancel"] = @(finishAfter);
                    if (failure) MLCError(errors, failure);
                    if (!queued || appendAfter || replaceAfter || finishAfter || !stream.isClosed) MLCError(errors, @"Cancellation failed to close/reject subsequent operations");
                }
                if (!queued || failure) deliver(nil, YES);
                [cancelDone fulfill];
            });
        }
    });
    BOOL stopped = MLCWait(cancelDone, deadline, @"Cancellation", errors);
    BOOL called = MLCWait(callbackDone, deadline, @"Cancelled revision callback", errors);
    accepting = NO;
    if (!stopped || !called) return nil;
    if (!cancelled || cancelled.isPublished || cancelled.document || (cancelled.status != MarklineStreamRenderStatusStale && cancelled.status != MarklineStreamRenderStatusClosed)) MLCError(errors, @"Cancelled pending revision was not rejected as stale/closed");
    return cancelled;
}

static NSDictionary *MLCStreamLifecycle(NSURL *output, MLCLocalImageLoader *loader) {
    NSMutableArray<NSString *> *errors = [NSMutableArray array];
    NSURL *directory = [output URLByAppendingPathComponent:@"lifecycle" isDirectory:YES];
    MLCMakeDirectory(directory, errors);
    NSTimeInterval started = CACurrentMediaTime(), deadline = started + MLCCaseTimeout;
    NSMutableDictionary *report = [@{@"schemaVersion": @1, @"id": @"pause-resume-cancel-replace", @"timeoutSeconds": @(MLCCaseTimeout), @"maxFrameAdvanceSeconds": @0.05, @"harnessCallsShowAll": @NO, @"screenshots": @[]} mutableCopy];
    NSMutableArray *profiles = [NSMutableArray array];
    MLCStreamHost *host = [MLCStreamHost new];
    MarklineStream *stream = nil, *fresh = nil;
    [loader.errors removeAllObjects];
    try {
        @try {
            [host startWithErrors:errors];
            stream = [[MarklineStream alloc] initWithParam:MLCParam(@"")];
            NSMutableString *initial = [NSMutableString stringWithString:@"# Pause and replace\n\n"];
            for (NSUInteger i = 0; i < 28; ++i) [initial appendFormat:@"Paragraph %02lu holds a reader's place while additional text is delivered. Existing content remains at the same scroll position.\n\n", (unsigned long)i];
            host.playback.playbackPaused = YES;
            NSMutableDictionary *firstProfile = [@{@"scenario": @"paused-input"} mutableCopy];
            MarklineStreamUpdate *first = MLCStreamSubmit(stream, MLCStreamAppend, initial, deadline, firstProfile, errors);
            [profiles addObject:firstProfile];
            if (!errors.count && [host accept:first replacing:NO]) {
                CGFloat pausedHeight = host.playback.displayHeight;
                for (NSUInteger i = 0; i < 3 && !errors.count; ++i) MLCStreamStep(host, deadline, errors);
                if (fabs(host.playback.displayHeight - pausedHeight) > 0.01) MLCError(errors, @"Paused playback advanced while receiving/frame stepping");
                report[@"pauseStable"] = @(fabs(host.playback.displayHeight - pausedHeight) <= 0.01);
                host.playback.playbackPaused = NO;
                while (host.playback.isPlaying && !errors.count) if (!MLCStreamStep(host, deadline, errors)) break;
                report[@"resumeProgressed"] = @(host.playback.displayHeight > pausedHeight);
                if (host.playback.displayHeight <= pausedHeight) MLCError(errors, @"Resumed playback did not make progress");
                [host readEarlier];
                if (!host.anchorActive) MLCError(errors, @"Lifecycle scenario failed to exercise manual reading");
                NSMutableString *extended = [initial mutableCopy];
                for (NSUInteger i = 0; i < 3 && !errors.count; ++i) {
                    NSString *tail = [NSString stringWithFormat:@"Reader-held append %lu grows the document without returning the viewport to the latest content.\n\n", (unsigned long)i];
                    [extended appendString:tail];
                    NSMutableDictionary *profile = [@{@"scenario": @"manual-reading-append", @"index": @(i)} mutableCopy];
                    MarklineStreamUpdate *update = MLCStreamSubmit(stream, MLCStreamAppend, tail, deadline, profile, errors);
                    [profiles addObject:profile];
                    if (!errors.count && [host accept:update replacing:NO]) MLCStreamStep(host, deadline, errors);
                }
                report[@"readerChecks"] = @(host.readerChecks);
                report[@"appendRevisionsHeld"] = @(host.manualReadRevisionCount);
                if (host.manualReadRevisionCount < 3 || !host.readerChecks || !host.anchorActive) MLCError(errors, @"Manual reader anchor was not held across three growing revisions");
                while (host.playback.isPlaying && !errors.count) if (!MLCStreamStep(host, deadline, errors)) break;
                [host returnToLatest];
                CGFloat gapBefore = MAX(0, host.scroll.contentSize.height - MLCViewportHeight) - host.scroll.contentOffset.y;
                if (!errors.count) MLCStreamStep(host, deadline, errors);
                CGFloat gapAfter = MAX(0, host.scroll.contentSize.height - MLCViewportHeight) - host.scroll.contentOffset.y;
                if (!host.following || gapAfter >= gapBefore) MLCError(errors, @"Host did not advance following after reader returned to the bottom");
                report[@"followingResumed"] = @(host.following && gapAfter < gapBefore);
                if (!errors.count) {
                    host.playback.playbackPaused = YES;
                    CGFloat previousHeight = host.playback.displayHeight;
                    [extended appendString:@"## Explicit replacement\n\nThis replacement deliberately extends the old source prefix.\n\n"];
                    NSMutableDictionary *profile = [@{@"scenario": @"prefix-extending-replacement"} mutableCopy];
                    MarklineStreamUpdate *replacement = MLCStreamSubmit(stream, MLCStreamReplace, extended, deadline, profile, errors);
                    [profiles addObject:profile];
                    if (!errors.count && [host accept:replacement replacing:YES]) {
                        BOOL reset = host.playback.displayHeight + 0.5 < previousHeight;
                        report[@"replacementResetReveal"] = @(reset);
                        if (!reset || host.playback.contentView.document != replacement.document.document) MLCError(errors, @"Explicit replacement failed to install/reset reveal");
                        auto current = host.playback.contentView.document;
                        CGFloat height = host.playback.displayHeight;
                        BOOL staleAccepted = [host.playback applyStreamUpdate:first replacingContent:NO];
                        report[@"staleRevisionRejected"] = @(!staleAccepted);
                        if (staleAccepted || host.playback.contentView.document != current || fabs(host.playback.displayHeight - height) > 0.01) MLCError(errors, @"Stale revision changed replacement playback");
                    }
                }
                if (!errors.count) {
                    NSMutableDictionary *cancellation = [NSMutableDictionary dictionary];
                    MarklineStreamUpdate *cancelled = MLCStreamCancelPending(stream, deadline, cancellation, errors);
                    report[@"cancellation"] = cancellation;
                    auto retained = host.playback.contentView.document;
                    if (cancelled && ([host.playback applyStreamUpdate:cancelled replacingContent:NO] || host.playback.contentView.document != retained)) MLCError(errors, @"Cancelled old session replaced mounted content");
                }
                if (!errors.count) {
                    [host resetEpoch];
                    [host.playback releaseContent];
                    if (host.playback.contentView || host.playback.isPlaying || host.playback.displayHeight != 0) MLCError(errors, @"releaseContent retained playback content/state");
                    host.completionCount = 0;
                    host.revision = 0;
                    [host sample:@"released-before-new-session"];
                    fresh = [[MarklineStream alloc] initWithParam:MLCParam(@"")];
                    NSString *source = @"# Fresh session\n\nThe cancelled source must not reappear.\n\n```txt\nfresh session only\n```\n\nEND_LIFECYCLE_SENTINEL\n";
                    NSMutableDictionary *profile = [@{@"scenario": @"new-session-after-cancel"} mutableCopy];
                    MarklineStreamUpdate *update = MLCStreamSubmit(fresh, MLCStreamAppend, source, deadline, profile, errors);
                    [profiles addObject:profile];
                    if (!errors.count && [host accept:update replacing:NO]) {
                        host.checkAppendHeight = YES;
                        host.playback.playbackPaused = NO;
                        MLCStreamStep(host, deadline, errors);
                        NSMutableDictionary *lastProfile = [@{@"scenario": @"new-session-finish"} mutableCopy];
                        MarklineStreamUpdate *final = !errors.count ? MLCStreamSubmit(fresh, MLCStreamFinish, nil, deadline, lastProfile, errors) : nil;
                        [profiles addObject:lastProfile];
                        if (!errors.count && [host accept:final replacing:NO] && MLCStreamDrain(host, deadline, errors)) {
                            MarklineDocument *full = MLCBuild(source, deadline, errors);
                            MLCStreamCompareFinal(full, final, host, source, @"lifecycle", @[@"END_LIFECYCLE_SENTINEL"], report, errors);
                            report[@"freshSessionCompleted"] = @(host.playback.isPlaybackComplete);
                        }
                    }
                }
            }
        } @catch (NSException *exception) { host.environmentFailure = host.environmentFailure || [exception.name isEqualToString:MLCEnvironmentException]; MLCError(errors, exception.description); }
    } catch (const std::exception& exception) { MLCError(errors, MLCString(exception.what())); }
    catch (...) { MLCError(errors, @"Unknown C++ lifecycle scenario exception"); }
    [stream cancel];
    [fresh cancel];
    [errors addObjectsFromArray:loader.errors];
    report[@"duration"] = @(CACurrentMediaTime() - started);
    report[@"events"] = host.events ?: @[];
    report[@"environmentFailure"] = @(host.environmentFailure);
    report[@"frameAdvances"] = @(host.frameAdvances);
    report[@"showAllInvocationCount"] = @(host.playback.showAllInvocationCount);
    if ([report[@"native"] isKindOfClass:NSMutableDictionary.class]) report[@"native"][@"errors"] = errors.copy;
    if ([report[@"full"] isKindOfClass:NSMutableDictionary.class]) report[@"full"][@"errors"] = errors.copy;
    [host close];
    MLCWriteJSON(profiles, [directory URLByAppendingPathComponent:@"profiles.json"], errors);
    MLCWriteJSON(host.trace ?: @[], [directory URLByAppendingPathComponent:@"heights.json"], errors);
    if (report[@"native"]) MLCWriteJSON(report[@"native"], [directory URLByAppendingPathComponent:@"native.json"], errors);
    if (report[@"full"]) MLCWriteJSON(report[@"full"], [directory URLByAppendingPathComponent:@"full.json"], errors);
    [report removeObjectForKey:@"native"];
    [report removeObjectForKey:@"full"];
    report[@"errors"] = errors.copy;
    report[@"passed"] = @(!errors.count);
    MLCWriteJSON(report, [directory URLByAppendingPathComponent:@"run.json"], errors);
    report[@"errors"] = errors.copy;
    report[@"passed"] = @(!errors.count);
    return report;
}

@interface MarklineLongStreamLoopXCTest : XCTestCase
@end

@implementation MarklineLongStreamLoopXCTest
- (void)testStreamingCorpusLoop {
    NSMutableArray<NSString *> *failures = [NSMutableArray array];
    MLCMain(^{
        if (!MLCWaitForForeground(failures)) return;
        NSURL *root = nil;
        NSDictionary *manifest = MLCManifest(self.class, &root, failures);
        if (!manifest) return;
        NSUInteger rounds = 2;
        NSDictionary<NSString *, NSString *> *environment = NSProcessInfo.processInfo.environment;
        NSString *override = environment[@"MARKLINE_CORPUS_ROUNDS"];
        if (!override.length) override = environment[@"SIMCTL_CHILD_MARKLINE_CORPUS_ROUNDS"];
        if (override.length) {
            NSScanner *scanner = [NSScanner scannerWithString:override];
            NSInteger value = 0;
            if ([scanner scanInteger:&value] && scanner.isAtEnd && value > 0) rounds = (NSUInteger)value;
            else MLCError(failures, @"MARKLINE_CORPUS_ROUNDS (or SIMCTL_CHILD_MARKLINE_CORPUS_ROUNDS) must be a positive integer");
        }
        self.executionTimeAllowance = (rounds * [manifest[@"cases"] count] + 1) * MLCCaseTimeout + 120;
        NSURL *output = [MLCOutputRoot() URLByAppendingPathComponent:@"stream" isDirectory:YES];
        MLCMakeDirectory(output, failures);
        NSLog(@"Markline streaming corpus output: %@", output.path);
        id<ImageDownloaderDelegate> previous = MarklineParam.imageDownloaderDelegate;
        MLCLocalImageLoader *loader = MLCInstallImages(root, failures);
        NSMutableArray *runs = [NSMutableArray array];
        NSDictionary *lifecycle = nil;
        BOOL environmentFailed = NO;
        @try {
            for (NSUInteger round = 1; round <= rounds && !environmentFailed; ++round) {
                NSUInteger chunkSize = round % 2 ? 257 : 1024;
                NSUInteger index = 0;
                for (id item in manifest[@"cases"]) {
                    @autoreleasepool {
                        NSDictionary *entry = [item isKindOfClass:NSDictionary.class] ? item : @{};
                        NSDictionary *run = MLCStreamCase(entry, index++, round, chunkSize, root, output, loader);
                        [runs addObject:run];
                        for (NSString *error in run[@"errors"]) [failures addObject:[NSString stringWithFormat:@"round=%lu chunk=%lu %@: %@", (unsigned long)round, (unsigned long)chunkSize, run[@"id"], error]];
                        NSLog(@"Markline stream round=%lu chunk=%lu %@: %lu errors", (unsigned long)round, (unsigned long)chunkSize, run[@"id"], (unsigned long)[run[@"errors"] count]);
                        if ([run[@"environmentFailure"] boolValue]) { environmentFailed = YES; break; }
                    }
                }
            }
            if (!environmentFailed) {
                lifecycle = MLCStreamLifecycle(output, loader);
                for (NSString *error in lifecycle[@"errors"]) [failures addObject:[@"lifecycle: " stringByAppendingString:error]];
                environmentFailed = [lifecycle[@"environmentFailure"] boolValue];
            }
            MLCWriteJSON(@{@"schemaVersion": @1, @"rounds": @(rounds), @"chunkUTF16Alternating": @[@257, @1024], @"timeoutPerCase": @(MLCCaseTimeout), @"environmentFailure": @(environmentFailed), @"cases": runs, @"lifecycle": lifecycle ?: @{}, @"errors": failures.copy}, [output URLByAppendingPathComponent:@"summary.json"], failures);
        } @finally { MarklineParam.imageDownloaderDelegate = previous; }
    });
    XCTAssertEqual(failures.count, 0u, @"Streaming corpus failures (%lu):\n%@", (unsigned long)failures.count, [failures componentsJoinedByString:@"\n"]);
}
@end

@interface MarklineLinkedImageAccessibilityXCTest : XCTestCase
@end

@implementation MarklineLinkedImageAccessibilityXCTest
- (void)testMultipleFailedImagesKeepTheirLinkTraitsAndIndependentRetryActions {
    MLCMain(^{
        id<ImageDownloaderDelegate> previous = MarklineParam.imageDownloaderDelegate;
        NSString *firstSource = @"https://example.org/a11y-first.png";
        NSString *href = @"https://example.org/a11y-record";
        @try {
            for (NSString *secondSource in @[@"https://example.org/a11y-second.png", firstSource]) {
                MLCLinkedImageLoader *loader = [[MLCLinkedImageLoader alloc] init];
                [MarklineEngine registerImageDownloader:loader];
                MarklineParam *param = [[MarklineParam alloc] init];
                param.maxWidth = 200;
                param.fontSize = 16;
                param.content = [NSString stringWithFormat:@"[![First](%@)![Second](%@)](%@)", firstSource, secondSource, href];
                MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
                XCTAssertNotNil(document);
                const auto snapshot = document.document->getAccessibilitySnapshot();
                auto linkNode = std::find_if(snapshot.nodes.begin(), snapshot.nodes.end(), [](const md::AccessibilityNode& node) { return node.role == md::AccessibilityRole::Link; });
                XCTAssertTrue(linkNode != snapshot.nodes.end());
                if (linkNode == snapshot.nodes.end()) continue;
                XCTAssertEqualObjects(MLCString(linkNode->url), href);
                XCTAssertEqual(linkNode->imageResourceIds.size(), [firstSource isEqualToString:secondSource] ? size_t(1) : size_t(2));
                MarklineView *view = [[MarklineView alloc] initWithDocument:document];
                view.delegate = loader;
                view.frame = CGRectMake(0, 0, 200, document.height);
                [view layoutIfNeeded];
                UIGraphicsBeginImageContextWithOptions(view.bounds.size, YES, 1);
                [view.layer renderInContext:UIGraphicsGetCurrentContext()];
                UIGraphicsEndImageContext();
                NSArray<UIAccessibilityElement *> *initial = view.accessibilityElements;
                XCTAssertEqual(initial.count, 1u);
                UIAccessibilityElement *link = initial.firstObject;
                XCTAssertTrue((link.accessibilityTraits & UIAccessibilityTraitLink) != 0);
                XCTAssertTrue((link.accessibilityTraits & UIAccessibilityTraitImage) != 0);
                XCTAssertEqual(loader.completions.count, 2u);
                for (id stored in loader.completions.copy) {
                    void (^complete)(UIImage *, NSError *) = stored;
                    complete(nil, [NSError errorWithDomain:@"linked-image-test" code:1 userInfo:nil]);
                }
                XCTAssertTrue(MLCPumpUntil(CACurrentMediaTime() + 5, ^BOOL { return view.accessibilityElements.count == 3; }));
                NSMutableArray<UIAccessibilityElement *> *retries = [NSMutableArray array];
                for (UIAccessibilityElement *element in view.accessibilityElements) if ([element.accessibilityIdentifier hasPrefix:@"markline.retry."]) [retries addObject:element];
                XCTAssertEqual(retries.count, 2u);
                if (retries.count == 2) XCTAssertNotEqualObjects(retries[0].accessibilityIdentifier, retries[1].accessibilityIdentifier);
                XCTAssertTrue([view.accessibilityElements containsObject:link]);
                XCTAssertTrue([link accessibilityActivate]);
                XCTAssertEqualObjects(loader.activatedURL, href);
                for (UIAccessibilityElement *retry in retries) {
                    const NSUInteger requests = loader.urls.count;
                    NSString *expected = [retry.accessibilityLabel containsString:@"First"] ? firstSource : secondSource;
                    XCTAssertTrue([retry accessibilityActivate]);
                    XCTAssertEqual(loader.urls.count, requests + 1);
                    XCTAssertEqualObjects(loader.urls.lastObject, expected);
                    XCTAssertFalse([retry accessibilityActivate]);
                }
                XCTAssertEqual(view.accessibilityElements.count, 1u);
                XCTAssertTrue([view.accessibilityElements containsObject:link]);
            }
        } @finally { MarklineParam.imageDownloaderDelegate = previous; }
    });
}
@end
