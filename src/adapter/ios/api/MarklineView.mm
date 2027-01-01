//
//  MarklineView.mm
//  Markline
//
//  Created by tsuijunxi on 19/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MarklineView.h"
#import "MarklinePlaybackView.h"
#import "MarklineParam.h"
#import <QuartzCore/QuartzCore.h>
#include "BlockContainerMountSpec.h"
#import "MarklineEngine.h"
#import "MarklineEngineInternal.h"
#import "MarklineStream.h"
#include "RenderDocument.h"
#include "RenderPlan.h"
#include "Graphics2D_iOS.h"
#include "MarklineSelectView.h"
#include "ValueBridge.h"
#include "../../../base/core/render/PlaybackTextFade.h"
#include "BlockContainerView.h"
#include "BlockContainerRenderView.h"
#include "BlockContainerMountTarget_iOS.h"
#include "MarklineEventAdapter.h"
#include "ImageView_iOS.h"
#include <memory>

// The document host keeps full geometry; only this child owns a raster backing store.
@interface MarklineView (DocumentPainting)
- (void)paintDocumentInRect:(CGRect)rect;
@end

@interface MarklinePaintView : UIView
@property (nonatomic, weak) MarklineView *documentView;
@end

@implementation MarklinePaintView
- (void)drawRect:(CGRect)rect {
    [self.documentView paintDocumentInRect:rect];
}
@end

static char MarklineViewportContext;

static void cancelImageLoads(UIView *root) {
    if ([root isKindOfClass:ImageView_iOS.class]) [(ImageView_iOS *)root cancelImageLoad];
    for (UIView *child in root.subviews) cancelImageLoads(child);
}

static void cancelUnusedImageLoads(UIView *root, const md::RenderDocument& document) {
    if ([root isKindOfClass:ImageView_iOS.class] && !document.usesResource([(ImageView_iOS *)root sourceURL].UTF8String ?: "")) [(ImageView_iOS *)root cancelImageLoad];
    for (UIView *child in root.subviews) cancelUnusedImageLoads(child, document);
}

@interface MarklineAccessibilityElement : UIAccessibilityElement
@property (nonatomic, weak) MarklineView *marklineView;
@property (nonatomic, assign) NSInteger targetIdentifier;
@property (nonatomic, assign) BOOL supportsActivation;
@property std::weak_ptr<const md::RenderDocument::PublishedRenderDocument> publication;
@property (nonatomic, copy) NSString *readableText;
@property (nonatomic, weak) UIButton *nativeButton;
@end

@interface MarklineDocument ()
@property std::shared_ptr<md::RenderDocument> document;
@end

@interface MarklineSelectView ()
@property std::shared_ptr<md::RenderDocument> document;
@end

@interface MarklineSearchOverlay : UIView
@property (nonatomic, copy) NSArray<MarklineSelectionSnapshot *> *matches;
@property (nonatomic, assign) NSInteger activeIndex;
@property (nonatomic, copy) CGRect (^project)(MarklineSelectionRect *);
@property (nonatomic, strong) CAShapeLayer *activeLayer;
@end

@implementation MarklineSearchOverlay
+ (Class)layerClass { return CAShapeLayer.class; }
- (instancetype)initWithFrame:(CGRect)frame {
    if ((self = [super initWithFrame:frame])) {
        self.userInteractionEnabled = NO;
        self.isAccessibilityElement = NO;
        self.activeIndex = -1;
        ((CAShapeLayer *)self.layer).fillColor = [UIColor colorWithRed:1 green:0.85 blue:0 alpha:0.30].CGColor;
        self.activeLayer = [CAShapeLayer layer];
        self.activeLayer.fillColor = [UIColor colorWithRed:1 green:0.55 blue:0 alpha:0.45].CGColor;
        [self.layer addSublayer:self.activeLayer];
    }
    return self;
}
- (void)layoutSubviews {
    [super layoutSubviews];
    CGMutablePathRef path = CGPathCreateMutable(), active = CGPathCreateMutable();
    for (NSUInteger i = 0; i < self.matches.count; ++i) for (MarklineSelectionRect *fragment in self.matches[i].fragments) {
        const CGRect rect = self.project ? self.project(fragment) : CGRectNull;
        if (!CGRectIsNull(rect) && !CGRectIsEmpty(rect)) CGPathAddRect((NSInteger)i == self.activeIndex ? active : path, nullptr, rect);
    }
    [CATransaction begin]; [CATransaction setDisableActions:YES];
    ((CAShapeLayer *)self.layer).path = path;
    self.activeLayer.path = active;
    [CATransaction commit];
    CGPathRelease(path); CGPathRelease(active);
}
@end

@interface MarklineView () <MarklineSelectViewDelegate, BlockContainerViewDelegate>
@property (nonatomic, strong) MarklinePaintView *paintSurface;
@property (nonatomic, strong) MarklineParam *param;
@property (nonatomic, copy) void (^documentBoundHandler)(MarklineDocument *);
@property std::shared_ptr<md::RenderDocument> document;
@property std::shared_ptr<md::Graphics2D_iOS> graphics;
@property std::shared_ptr<md::Color_iOS> foreground;

@property (nonatomic, strong) UILongPressGestureRecognizer *longPressGesture;
@property (nonatomic, strong) UITapGestureRecognizer *tapGesture;
@property (nonatomic, strong) UIPanGestureRecognizer *selectionPanGesture;
@property (nonatomic, strong) MarklineSelectView *selectView;
@property (nonatomic, strong) MarklineSearchOverlay *searchOverlay;
@property (nonatomic, copy, readwrite) NSArray<MarklineSelectionSnapshot *> *searchMatches;
@property (nonatomic) md::TextSummary summaryInfo;
@property std::weak_ptr<const md::RenderDocument::PublishedRenderDocument> summaryPublication;
@property (nonatomic) NSUInteger calculatedSummaryLimit;
@property (nonatomic) BOOL summarySavedClipping;
@property (nonatomic, strong) UIButton *summaryButton;
@property (nonatomic, assign) NSUInteger interactionGeneration;
@property (nonatomic, assign) NSUInteger capturedInteractionGeneration;
@property (nonatomic, assign) BOOL interactionCanceled;
@property (nonatomic, strong) NSMutableDictionary<NSString *, BlockContainerView *> *blockContainers;
@property (nonatomic, copy) void (^playbackGeometryDidChangeHandler)(void);
@property (nonatomic) BOOL hasPlaybackTextFade;
@property (nonatomic, weak) BlockContainerView *activePlaybackHost;
@property (nonatomic, weak) BlockContainerView *selectionBlockContainer;
@property (nonatomic, assign) BOOL selectionBlockContainerWasScrollEnabled;
@property (nonatomic, strong) CADisplayLink *selectionAutoScrollLink;
@property (nonatomic, assign) CGPoint selectionAutoScrollViewPoint;
@property (nonatomic, assign) CGFloat selectionAutoScrollVelocityX;
@property (nonatomic, assign) CGFloat selectionAutoScrollVelocityY;
@property (nonatomic, weak) UIScrollView *selectionVerticalScrollView;
@property (nonatomic, strong) NSMapTable<UIPanGestureRecognizer *, NSNumber *> *selectionAncestorPans;
@property (nonatomic, assign) CGPoint selectionAutoScrollViewportPoint;
@property (nonatomic, assign) MarklineSelectEvent selectionAutoScrollEvent;
@property (nonatomic, copy) NSArray<MarklineAccessibilityElement *> *documentAccessibilityElements;
@property (nonatomic, strong) NSMutableDictionary<NSString *, MarklineAccessibilityElement *> *readingElements;
@property std::weak_ptr<const md::RenderDocument::PublishedRenderDocument> readingPublication;
@property (nonatomic, strong) dispatch_queue_t relayoutQueue;
@property (nonatomic, assign) NSUInteger relayoutGeneration;
@property (nonatomic, assign) CGFloat requestedRelayoutWidth;
@property (nonatomic, strong, nullable) MarklineParam *pendingAppearance;
@property (nonatomic, strong) NSHashTable<UIScrollView *> *viewportScrollViews;
@property (nonatomic, assign) CGRect lastVisibleRect;
- (void)mountBlockContainersAfter:(const md::BlockContainerRenderPlanSplit *)previous;
- (void)mountBlockContainersAfter:(const md::BlockContainerRenderPlanSplit *)previous playbackHost:(BlockContainerView *)host;
- (void)refreshAccessibilityElements;
- (BOOL)activateAccessibilityTarget:(NSInteger)targetIdentifier;
- (void)displaySearchMatches:(NSArray<MarklineSelectionSnapshot *> *)matches;
- (void)refreshSummary;
- (CGFloat)summaryContentHeight;
- (void)toggleSummary;
- (MarklineAccessibilityElement *)summaryAccessibilityElement;
- (BOOL)dispatchActivateEvent:(const std::shared_ptr<const md::ActivateEvent>&)event;
- (MarklineAccessibilityElement *)readingElementForIdentity:(NSString *)identity;
- (void)relayoutToWidth:(CGFloat)width force:(BOOL)force completion:(nullable void (^)(BOOL adopted))completion;
- (void)rebuildWithParam:(MarklineParam *)param completion:(nullable void (^)(BOOL adopted))completion;
@end

@implementation MarklineAccessibilityElement

- (BOOL)isCurrent {
    MarklineView *view = self.marklineView;
    return view && view.document && self.publication.lock() == view.document->presentationSnapshot() && [view.accessibilityElements containsObject:self];
}

- (BOOL)accessibilityActivate {
    if (self.nativeButton) {
        if (![self isCurrent] || self.nativeButton.hidden || !self.nativeButton.enabled || ![self.nativeButton isDescendantOfView:self.marklineView]) return NO;
        [self.nativeButton sendActionsForControlEvents:UIControlEventTouchUpInside];
        return YES;
    }
    return [self isCurrent] && self.supportsActivation && [self.marklineView activateAccessibilityTarget:self.targetIdentifier];
}

- (BOOL)performTextCopy:(UIAccessibilityCustomAction *)action {
    if (![self isCurrent] || !self.readableText) return NO;
    UIPasteboard.generalPasteboard.string = self.readableText;
    return YES;
}

@end

@implementation MarklineSelectionAction
- (instancetype)initWithIdentifier:(NSString *)identifier title:(NSString *)title {
    NSParameterAssert(identifier.length > 0 && title.length > 0 && ![identifier hasPrefix:@"markline."]);
    if ((self = [super init])) { _identifier = [identifier copy]; _title = [title copy]; }
    return self;
}
@end

@implementation MarklineView

- (BOOL)isSummaryCollapsed {
    return self.summaryLineLimit > 0 && _summaryInfo.truncated && !self.summaryExpanded;
}

- (CGFloat)summaryContentHeight {
    return self.isSummaryCollapsed ? _summaryInfo.contentHeight : (_document ? _document->getDocumentHeight() : 0);
}

- (CGFloat)displayHeight {
    return self.summaryContentHeight + (self.summaryLineLimit > 0 && _summaryInfo.truncated ? 44 : 0);
}

- (void)setSummaryLineLimit:(NSUInteger)limit {
    if (!NSThread.isMainThread || _summaryLineLimit == limit) return;
    if (_summaryLineLimit == 0 && limit > 0) self.summarySavedClipping = self.clipsToBounds;
    _summaryLineLimit = limit;
    self.clipsToBounds = limit > 0 ? YES : self.summarySavedClipping;
    [self cancelSelection];
    [self clearSearchHighlights];
    [self refreshSummary];
}

- (void)setSummaryExpanded:(BOOL)expanded {
    if (!NSThread.isMainThread || _summaryExpanded == expanded) return;
    _summaryExpanded = expanded;
    if (self.summaryLineLimit == 0) return;
    [self cancelSelection];
    [self clearSearchHighlights];
    [self refreshSummary];
}

- (void)toggleSummary {
    self.summaryExpanded = !self.summaryExpanded;
}

- (void)refreshSummary {
    const auto publication = _document ? _document->presentationSnapshot() : nullptr;
    if (self.summaryPublication.lock() != publication || self.calculatedSummaryLimit != self.summaryLineLimit) {
        self.summaryInfo = _document && self.summaryLineLimit > 0 ? _document->summarize(self.summaryLineLimit) : md::TextSummary();
        self.summaryPublication = publication;
        self.calculatedSummaryLimit = self.summaryLineLimit;
    }
    const BOOL hasFooter = self.summaryLineLimit > 0 && _summaryInfo.truncated;
    if (hasFooter && !self.summaryButton) {
        self.summaryButton = [UIButton buttonWithType:UIButtonTypeSystem];
        self.summaryButton.titleLabel.font = [UIFont systemFontOfSize:14];
        self.summaryButton.titleLabel.adjustsFontSizeToFitWidth = YES;
        self.summaryButton.titleLabel.minimumScaleFactor = 0.5;
        self.summaryButton.accessibilityIdentifier = @"markline.summary.toggle";
        [self.summaryButton addTarget:self action:@selector(toggleSummary) forControlEvents:UIControlEventTouchUpInside];
        [self addSubview:self.summaryButton];
    }
    self.summaryButton.hidden = !hasFooter;
    self.summaryButton.backgroundColor = self.param.backgroundColor && CGColorGetAlpha(self.param.backgroundColor.CGColor) > 0 ? self.param.backgroundColor : UIColor.whiteColor;
    self.summaryButton.tintColor = self.param.foregroundColor;
    [self.summaryButton setTitle:self.isSummaryCollapsed ? @"Show more" : @"Show less" forState:UIControlStateNormal];
    self.summaryButton.frame = CGRectMake(0, self.summaryContentHeight, self.bounds.size.width, 44);
    if (self.isSummaryCollapsed) for (BlockContainerView *host in self.blockContainers.allValues) host.scrollView.contentOffset = CGPointZero;
    if (self.summaryButton) [self bringSubviewToFront:self.summaryButton];
    [self invalidateIntrinsicContentSize];
    [self setNeedsLayout];
    // Binding already invalidates changed paint bounds. A summary adds its own clip.
    if (self.summaryLineLimit || self.summaryButton) [self setNeedsDisplay];
    // The container getter builds the current reading order on demand. Once
    // queried, keep existing elements up to date for focused assistive clients.
    // A summary notification below also needs a concrete focus target.
    if (hasFooter || self.readingElements || UIAccessibilityIsVoiceOverRunning()) {
        [self refreshAccessibilityElements];
    }
    if (self.summaryChangeHandler) self.summaryChangeHandler(!self.isSummaryCollapsed, self.displayHeight);
    if (self.isSummaryCollapsed) {
        for (UIView *ancestor = self.superview; ancestor; ancestor = ancestor.superview) if ([ancestor isKindOfClass:UIScrollView.class]) {
            UIScrollView *scroll = (UIScrollView *)ancestor;
            const CGRect rect = [self convertRect:CGRectMake(0, 0, self.bounds.size.width, MIN(self.summaryContentHeight, scroll.bounds.size.height)) toView:scroll];
            [scroll scrollRectToVisible:rect animated:NO];
            break;
        }
    }
    if (hasFooter) {
        UIAccessibilityPostNotification(UIAccessibilityLayoutChangedNotification, self.documentAccessibilityElements.firstObject);
    }
}

- (UIView *)hitTest:(CGPoint)point withEvent:(UIEvent *)event {
    UIView *hit = [super hitTest:point withEvent:event];
    if (!hit || !self.isSummaryCollapsed || hit == self.summaryButton || [hit isDescendantOfView:self.summaryButton]) return hit;
    return self;
}

- (NSString *)selectedText {
    const auto update = _document ? _document->selectionUpdate() : md::SelectionUpdate();
    const auto& text = update.snapshot.selectedText;
    return update.active() ? [[NSString alloc] initWithBytes:text.data() length:text.size() encoding:NSUTF8StringEncoding] ?: @"" : @"";
}

- (BOOL)selectAllText {
    if (!NSThread.isMainThread || !_document || self.isSummaryCollapsed) return NO;
    [self cancelActiveSelectionInteraction];
    const auto source = _document;
    const auto event = source->createSelectAllEvent();
    if (!event) return NO;
    MarklineSelectionEvent *platform = [MarklineEventAdapter selectionEventFromCore:*event];
    const BOOL accepted = ![self.delegate respondsToSelector:@selector(marklineView:handleEvent:)] || [self.delegate marklineView:self handleEvent:platform] == MarklineEventDispositionContinue;
    if (!accepted || _document != source) {
        source->createSelectionEvent(0, 0, 0, 0, md::SelectionPhase::Cancel, md::EventOrigin::Programmatic);
        return NO;
    }
    self.selectView.selectionActions = self.selectionActions;
    [self.selectView showSelectionEvent:platform];
    return YES;
}

- (void)cancelSelection {
    if (NSThread.isMainThread) [self cancelActiveSelectionInteraction];
}

- (BOOL)copyCodeBlockWithIdentifier:(NSString *)identifier {
    if (!NSThread.isMainThread || !_document || identifier.length == 0 || self.isSummaryCollapsed) return NO;
    const auto blockContainers = _document->getBlockContainerRenderPlanSplit();
    if (!blockContainers) return NO;
    const std::string key(identifier.UTF8String ?: "", [identifier lengthOfBytesUsingEncoding:NSUTF8StringEncoding]);
    for (const auto& host : blockContainers->containers) {
        if (host.spec.kind != md::BlockContainerKind::CodeBlock || host.spec.identifier != key) continue;
        const auto& text = host.spec.codeText();
        UIPasteboard.generalPasteboard.string = [[NSString alloc] initWithBytes:text.data() length:text.size() encoding:NSUTF8StringEncoding] ?: @"";
        return YES;
    }
    return NO;
}

- (void)blockContainerViewDidRequestCodeCopy:(BlockContainerView *)host {
    for (NSString *identifier in self.blockContainers) {
        if (self.blockContainers[identifier] == host) { [self copyCodeBlockWithIdentifier:identifier]; return; }
    }
}

- (NSUInteger)highlightText:(NSString *)query caseSensitive:(BOOL)caseSensitive limit:(NSUInteger)limit {
    if (!NSThread.isMainThread || !_document || self.isSummaryCollapsed) return 0;
    NSMutableArray *matches = [NSMutableArray array];
    const std::string text(query.UTF8String ?: "", [query lengthOfBytesUsingEncoding:NSUTF8StringEncoding]);
    for (const auto& match : _document->findText(text, caseSensitive, limit)) [matches addObject:[MarklineEventAdapter selectionSnapshotFromCore:match]];
    [self displaySearchMatches:matches];
    return matches.count;
}

- (BOOL)applySearchResults:(NSArray<MarklineSelectionSnapshot *> *)matches fromDocument:(MarklineDocument *)source {
    if (!NSThread.isMainThread || !_document || source.document != _document || self.isSummaryCollapsed) return NO;
    [self displaySearchMatches:matches.count <= 10000 ? matches : [matches subarrayWithRange:NSMakeRange(0, 10000)]];
    return YES;
}

- (void)displaySearchMatches:(NSArray<MarklineSelectionSnapshot *> *)matches {
    self.searchMatches = matches;
    if (!self.searchOverlay) {
        self.searchOverlay = [[MarklineSearchOverlay alloc] initWithFrame:self.bounds];
        __weak MarklineView *weakSelf = self;
        self.searchOverlay.project = ^CGRect(MarklineSelectionRect *fragment) {
            MarklineView *view = weakSelf;
            if (!view) return CGRectNull;
            return fragment.blockContainerIdentifier.length ? [view selectView:nil visibleRectForDocumentRect:fragment.rect blockContainerIdentifier:fragment.blockContainerIdentifier] : fragment.rect;
        };
        [self addSubview:self.searchOverlay];
    }
    self.searchOverlay.matches = matches;
    self.activeSearchResultIndex = -1;
    self.searchOverlay.hidden = matches.count == 0;
    [self.searchOverlay setNeedsLayout];
    if (_selectView) [self bringSubviewToFront:_selectView];
}

- (void)setActiveSearchResultIndex:(NSInteger)index {
    _activeSearchResultIndex = index >= 0 && (NSUInteger)index < self.searchMatches.count ? index : -1;
    self.searchOverlay.activeIndex = _activeSearchResultIndex;
    [self.searchOverlay setNeedsLayout];
}

- (void)clearSearchHighlights {
    if (!NSThread.isMainThread) return;
    self.searchMatches = @[];
    self.searchOverlay.matches = @[];
    self.searchOverlay.hidden = YES;
    self.activeSearchResultIndex = -1;
    [self.searchOverlay setNeedsLayout];
}

- (BOOL)scrollToAnchor:(NSString *)anchor animated:(BOOL)animated {
    if (!NSThread.isMainThread || !_document || !self.superview || self.bounds.size.height <= 0 || self.isSummaryCollapsed) return NO;
    NSString *identifier = [anchor hasPrefix:@"#"] ? [[anchor substringFromIndex:1] stringByRemovingPercentEncoding] : anchor;
    if (!identifier.length) return NO;
    const std::string key(identifier.UTF8String ?: "", [identifier lengthOfBytesUsingEncoding:NSUTF8StringEncoding]);
    const auto document = _document;
    const auto publication = document->presentationSnapshot();
    for (const auto& heading : document->getHeadings()) {
        if (heading.identifier != key) continue;
        for (UIView *ancestor = self.superview; ancestor; ancestor = ancestor.superview) {
            if (![ancestor isKindOfClass:UIScrollView.class]) continue;
            UIScrollView *scroll = (UIScrollView *)ancestor;
            if (!scroll.scrollEnabled || scroll.bounds.size.height <= 0 || scroll.contentSize.height <= scroll.bounds.size.height - scroll.adjustedContentInset.top - scroll.adjustedContentInset.bottom) continue;
            const CGRect rect = [self convertRect:CGRectMake(heading.rect.x, heading.rect.y, heading.rect.width, heading.rect.height) toView:scroll];
            const CGFloat minimum = -scroll.adjustedContentInset.top;
            const CGFloat maximum = MAX(minimum, scroll.contentSize.height - scroll.bounds.size.height + scroll.adjustedContentInset.bottom);
            [self cancelSelection];
            if (_document != document || document->presentationSnapshot() != publication || ![self isDescendantOfView:scroll]) return NO;
            [scroll setContentOffset:CGPointMake(scroll.contentOffset.x, MIN(maximum, MAX(minimum, rect.origin.y - scroll.adjustedContentInset.top))) animated:animated];
            return YES;
        }
        return NO;
    }
    return NO;
}

- (CGRect)selectionViewportRectForSelectView:(MarklineSelectView *)selectView {
    return md::Graphics2D_iOS::visibleRect(self);
}

- (void)selectView:(MarklineSelectView *)selectView didInvokeAction:(NSString *)identifier {
    if (!_document || !_selectView.hasSelection) return;
    if ([identifier isEqualToString:@"markline.selectAll"]) { [self selectAllText]; return; }
    NSString *text = self.selectedText;
    if ([identifier isEqualToString:@"markline.copy"] && text.length > 0) UIPasteboard.generalPasteboard.string = text;
    const BOOL custom = self.selectionActions.count > 0 && [self.selectionActions indexOfObjectPassingTest:^BOOL(MarklineSelectionAction *action, NSUInteger index, BOOL *stop) {
        return [action.identifier isEqualToString:identifier];
    }] != NSNotFound;
    if (!custom && ![identifier isEqualToString:@"markline.copy"] && ![identifier isEqualToString:@"markline.cancel"]) return;
    [self cancelSelection];
    if (custom && self.selectionActionHandler) self.selectionActionHandler(identifier, text);
}

- (instancetype)initWithContent:(NSString * _Nonnull)content {
    MarklineParam *param = [[MarklineParam alloc] init];
    param.fontSize = 14.f;
    param.fontName = @"PingFangSC";
    param.content = content;
    param.maxWidth = [UIScreen mainScreen].bounds.size.width - 32.f;
    param.lineSpace = 0.35;
    param.align = MarklineAlignNatural;
    param.enableSemanticContentRightToLeft = NO;
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    if (!document || !document.document) return nil;
    return [self initWithDocument:document];
}

- (instancetype)initWithDocument:(MarklineDocument *)document {
    MarklineParam *param = document.param;
    if (!param || !document.document) return nil;
    if (self = [super init]) {
        _param = param;
        _document = document.document;
        _selectionActions = @[];
        _searchMatches = @[];
        _activeSearchResultIndex = -1;
        _blockContainers = [NSMutableDictionary dictionary];
        _relayoutQueue = dispatch_queue_create("com.markline.view-relayout", DISPATCH_QUEUE_SERIAL);
        _requestedRelayoutWidth = _param.maxWidth;
        self.isAccessibilityElement = NO;
        _paintSurface = [[MarklinePaintView alloc] initWithFrame:CGRectZero];
        _paintSurface.documentView = self;
        _paintSurface.userInteractionEnabled = NO;
        _paintSurface.isAccessibilityElement = NO;
        _paintSurface.opaque = NO;
        [self addSubview:_paintSurface];
        [self setupConfig];
        [self setupLongPressGesture];
        [self setupSelectionPanGesture];
        [self setupTapGesture];
        [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(imageIntrinsicSizeDidChange:) name:MarklineImageIntrinsicSizeDidChangeNotification object:nil];
        [self mountBlockContainersAfter:nullptr];
        [self setNeedsDisplay];
    }
    return self;
}

- (BOOL)applyStreamUpdate:(MarklineStreamUpdate *)update {
    if (!NSThread.isMainThread) return NO;
    if (!update.isPublished || !update.document || !update.document.document) return NO;
    return [self bindDocument:update.document];
}

- (BOOL)bindDocument:(MarklineDocument *)document {
    return [self bindDocument:document preservingPlayback:NO];
}

// The playback owner supplies the next mask or clears playback in the same
// presentation. Ordinary document binds must never inherit an old mask.
- (BOOL)bindPlaybackDocument:(MarklineDocument *)document {
    return [self bindDocument:document preservingPlayback:YES];
}

- (BOOL)bindDocument:(MarklineDocument *)document preservingPlayback:(BOOL)playback {
    if (!NSThread.isMainThread) return NO;
    // The document getter already returns an independent parameter snapshot.
    MarklineParam *nextParam = document.param;
    if (!nextParam || !document.document) return NO;

    cancelUnusedImageLoads(self, *document.document);
    [self cancelActiveSelectionInteraction];
    ++self.relayoutGeneration;
    self.pendingAppearance = nil;
    self.requestedRelayoutWidth = NAN;
    const BOOL colorsChanged = ![self.param.foregroundColor isEqual:nextParam.foregroundColor] || ![self.param.backgroundColor isEqual:nextParam.backgroundColor];
    const auto previousSplit = _document && !colorsChanged ? _document->getBlockContainerRenderPlanSplit() : nullptr;
    const auto previousPlan = _document ? _document->getMainRenderPlan() : nullptr;
    _document = document.document;
    [self clearSearchHighlights];
    const auto nextPlan = _document->getMainRenderPlan();
    // The engine and stream store the source on the immutable parameter snapshot.
    nextParam.presentationSourceEnd = _document->getPresentationSourceEnd();
    _param = nextParam;
    if (colorsChanged) [self setupConfig];
    [self mountBlockContainersAfter:previousSplit.get() playbackHost:playback && !colorsChanged ? self.activePlaybackHost : nil];
    UIAccessibilityPostNotification(UIAccessibilityLayoutChangedNotification, nil);
    [self invalidateIntrinsicContentSize];
    [self setNeedsLayout];
    if (!colorsChanged && previousPlan && nextPlan && nextPlan->compatiblePaintInputs(*previousPlan)) {
        const md::FrameRect damage = nextPlan->damageFrom(*previousPlan);
        if (damage.width > 0.0 && damage.height > 0.0) [self setNeedsDisplayInRect:CGRectMake(damage.x, damage.y, damage.width, damage.height)];
    } else {
        [self setNeedsDisplay];
    }
    if (self.documentBoundHandler) self.documentBoundHandler(document);
    return YES;
}

- (void)layoutSubviews {
    [super layoutSubviews];
    [self updateVisiblePaintRect];
    if (_selectView) _selectView.frame = self.bounds;
    if (_searchOverlay) _searchOverlay.frame = self.bounds;
    _summaryButton.frame = CGRectMake(0, self.summaryContentHeight, self.bounds.size.width, 44);
    const CGFloat width = CGRectGetWidth(self.bounds);
    if (width > 0.0 && ABS(width - self.param.maxWidth) > 0.5 && ABS(width - self.requestedRelayoutWidth) > 0.5) {
        [self relayoutToWidth:width completion:nil];
    }
}

- (void)relayoutToWidth:(CGFloat)width completion:(void (^)(BOOL))completion {
    [self relayoutToWidth:width force:NO completion:completion];
}

- (void)relayoutToWidth:(CGFloat)width force:(BOOL)force completion:(void (^)(BOOL))completion {
    if (!NSThread.isMainThread) {
        dispatch_async(dispatch_get_main_queue(), ^{ [self relayoutToWidth:width force:force completion:completion]; });
        return;
    }
    if (!_document || !isfinite(width) || width <= 0.0) {
        if (completion) completion(NO);
        return;
    }
    if (!force && !self.pendingAppearance && ABS(width - self.param.maxWidth) <= 0.5) {
        if (completion) completion(YES);
        return;
    }

    MarklineParam *nextParam = [(self.pendingAppearance ?: self.param) copy];
    nextParam.maxWidth = width;
    [self rebuildWithParam:nextParam completion:completion];
}

// Main-thread gate shared by width and appearance rebuild completion.
- (BOOL)acceptsRelayoutFrom:(const std::shared_ptr<md::RenderDocument>&)source
               generation:(NSUInteger)generation width:(CGFloat)width {
    const CGFloat currentWidth = CGRectGetWidth(self.bounds);
    return self.relayoutGeneration == generation && self.document == source &&
        (currentWidth <= 0.0 || ABS(currentWidth - width) <= 0.5);
}

- (void)updateAppearanceWithParam:(MarklineParam *)param completion:(void (^)(BOOL))completion {
    MarklineParam *snapshot = [param copy];
    if (!NSThread.isMainThread) {
        dispatch_async(dispatch_get_main_queue(), ^{ [self updateAppearanceWithParam:snapshot completion:completion]; });
        return;
    }
    if (!_document || !snapshot) {
        if (completion) completion(NO);
        return;
    }
    snapshot.layoutStyle = snapshot.layoutStyle ?: self.param.layoutStyle;
    snapshot.maxWidth = CGRectGetWidth(self.bounds) > 0.0 ? CGRectGetWidth(self.bounds) : self.param.maxWidth;
    self.pendingAppearance = snapshot;
    [self rebuildWithParam:snapshot completion:completion];
}

- (void)rebuildWithParam:(MarklineParam *)param completion:(void (^)(BOOL))completion {
    if (!_document) {
        if (completion) completion(NO);
        return;
    }

    const CGFloat width = param.maxWidth;
    const NSUInteger generation = ++self.relayoutGeneration;
    self.requestedRelayoutWidth = width;
    const std::shared_ptr<md::RenderDocument> sourceDocument = _document;
    MarklineParam *nextParam = [param copy];
    nextParam.content = self.param.content;
    nextParam.presentationSourceEnd = sourceDocument->getPresentationSourceEnd();
    __weak MarklineView *weakSelf = self;
    __block BOOL completed = NO;
    void (^adopt)(MarklineDocument *) = ^(MarklineDocument *nextDocument) {
        dispatch_async(dispatch_get_main_queue(), ^{
            MarklineView *strongSelf = weakSelf;
            if (completed) { return; }

            completed = YES;
            BOOL current = strongSelf && [strongSelf acceptsRelayoutFrom:sourceDocument generation:generation width:width];
            if (!current || !nextDocument || !nextDocument.document || nextDocument.document == sourceDocument) {
                if (strongSelf && strongSelf.relayoutGeneration == generation) {
                    strongSelf.requestedRelayoutWidth = NAN;
                    strongSelf.pendingAppearance = nil;
                }
                if (completion) completion(NO);
                return;
            }
            [strongSelf cancelActiveSelectionInteraction];
            cancelUnusedImageLoads(strongSelf, *nextDocument.document);
            strongSelf.param = nextDocument.param ?: nextParam;
            strongSelf.document = nextDocument.document;
            [strongSelf clearSearchHighlights];
            strongSelf.pendingAppearance = nil;
            [strongSelf setupConfig];
            [strongSelf mountBlockContainersAfter:nullptr];
            [strongSelf invalidateIntrinsicContentSize];
            [strongSelf setNeedsLayout];
            [strongSelf setNeedsDisplay];
            if (strongSelf.documentBoundHandler) strongSelf.documentBoundHandler(nextDocument);
            UIAccessibilityPostNotification(UIAccessibilityLayoutChangedNotification, nil);
            if (completion) completion(YES);
        });
    };

    if (self.relayoutHandler) {
        self.relayoutHandler(nextParam, adopt);
        return;
    }

    dispatch_async(self.relayoutQueue, ^{
        adopt([MarklineEngine buildDocumentWithParam:nextParam]);
    });
}

- (void)imageIntrinsicSizeDidChange:(NSNotification *)notification {
    NSString *resource = [notification.object isKindOfClass:NSString.class] ? notification.object : nil;
    if (!_document || resource.length == 0 || !_document->usesResource(resource.UTF8String ?: "")) return;
    const CGFloat width = CGRectGetWidth(self.bounds) > 0.0 ? CGRectGetWidth(self.bounds) : self.param.maxWidth;
    [self relayoutToWidth:width force:YES completion:nil];
}

- (void)dealloc {
    for (UIPanGestureRecognizer *pan in _selectionAncestorPans) pan.enabled = [[_selectionAncestorPans objectForKey:pan] boolValue];
    cancelImageLoads(self);
    for (UIScrollView *scrollView in _viewportScrollViews) [scrollView removeObserver:self forKeyPath:@"contentOffset" context:&MarklineViewportContext];
    [NSNotificationCenter.defaultCenter removeObserver:self];
    [_selectionAutoScrollLink invalidate];
}

- (void)didMoveToWindow {
    [super didMoveToWindow];
    if (!self.window) [self endSelectionGesture];
    [self observeViewportScrollViews];
}

- (void)didMoveToSuperview {
    [super didMoveToSuperview];
    [self endSelectionGesture];
    [self observeViewportScrollViews];
}

- (void)observeViewportScrollViews {
    for (UIScrollView *scrollView in _viewportScrollViews) [scrollView removeObserver:self forKeyPath:@"contentOffset" context:&MarklineViewportContext];
    _viewportScrollViews = [NSHashTable weakObjectsHashTable];
    if (!self.window) return;
    for (UIView *ancestor = self.superview; ancestor; ancestor = ancestor.superview) {
        if (![ancestor isKindOfClass:UIScrollView.class]) continue;
        UIScrollView *scrollView = (UIScrollView *)ancestor;
        [_viewportScrollViews addObject:scrollView];
        [scrollView addObserver:self forKeyPath:@"contentOffset" options:0 context:&MarklineViewportContext];
    }
    [self updateVisiblePaintRect];
}

- (void)observeValueForKeyPath:(NSString *)keyPath ofObject:(id)object change:(NSDictionary *)change context:(void *)context {
    if (context == &MarklineViewportContext) {
        [self updateVisiblePaintRect];
        return;
    }
    [super observeValueForKeyPath:keyPath ofObject:object change:change context:context];
}

- (CGRect)marklineFormulaViewport {
    return self.paintSurface.bounds;
}

- (void)updateVisiblePaintRect {
    CGRect visible = md::Graphics2D_iOS::paintViewportRect(self);
    // A bounded playback host may clip a full-height document even when
    // there is no UIScrollView. Keep document and attachment geometry intact.
    UIView *host = self.superview;
    if ([host isKindOfClass:MarklinePlaybackView.class] && host.clipsToBounds && !CGRectIsEmpty(host.bounds)) {
        visible = CGRectIntersection(visible, [self convertRect:host.bounds fromView:host]);
        if (CGRectIsNull(visible)) visible = CGRectZero;
    }
    const BOOL viewportChanged = !CGRectEqualToRect(visible, _lastVisibleRect);
    _lastVisibleRect = visible;
    CGRect paintRect = visible;
    // A hosted block may fill the viewport after the last main-canvas line
    // has scrolled away. Keep the full viewport for the host and overlays.
    // A pending native unmount still needs a normal paint transaction.
    if (_blockContainers.count && _document && _graphics && !_graphics->hasMountedViews() &&
        !CGRectIsEmpty(visible)) {
        const auto plan = _document->getMainRenderPlan();
        md::FrameRect ink;
        if (plan && plan->commands.empty()) {
            paintRect = CGRectZero;
        } else if (plan && plan->indexedPaintBounds(ink)) {
            const CGFloat top = floor(ink.y);
            paintRect = CGRectIntersection(visible, CGRectMake(visible.origin.x, top,
                visible.size.width, ceil(ink.y + ink.height) - top));
        }
    }
    const CGFloat scale = self.window.screen.scale ?: UIScreen.mainScreen.scale;
    if (!CGRectIsEmpty(paintRect) && !CGRectIsNull(paintRect)) {
        paintRect = CGRectIntersection(self.bounds, CGRectMake(floor(CGRectGetMinX(paintRect) * scale) / scale,
            floor(CGRectGetMinY(paintRect) * scale) / scale,
            (ceil(CGRectGetMaxX(paintRect) * scale) - floor(CGRectGetMinX(paintRect) * scale)) / scale,
            (ceil(CGRectGetMaxY(paintRect) * scale) - floor(CGRectGetMinY(paintRect) * scale)) / scale));
    } else paintRect = CGRectZero;
    // Content can move even if the viewport did not. Conversely, scrolling
    // within a long code block need not repaint a blank main surface.
    if (!CGRectEqualToRect(paintRect, self.paintSurface.bounds)) {
        [UIView performWithoutAnimation:^{
            self.paintSurface.hidden = CGRectIsEmpty(paintRect);
            if (self.paintSurface.hidden) self.paintSurface.layer.contents = nil;
            self.paintSurface.frame = paintRect;
            self.paintSurface.bounds = paintRect;
        }];
        if (!CGRectIsEmpty(paintRect)) [self.paintSurface setNeedsDisplay];
    }
    if (!viewportChanged) return;
    for (BlockContainerView *host in _blockContainers.allValues) {
        [host updateVisiblePaintRect];
    }
}

- (void)willMoveToSuperview:(UIView *)newSuperview {
    if (!newSuperview) [self cancelActiveSelectionInteraction];
    [super willMoveToSuperview:newSuperview];
}

- (void)setupConfig {
    // setup graphics
    _graphics = std::make_shared<md::Graphics2D_iOS>();
    _graphics->parentView = self;

    // setup color
    _foreground = md::ValueBridge::color(_param.foregroundColor ?: [UIColor blackColor]);
    _graphics->setColor(_foreground);
    self.backgroundColor = _param.backgroundColor ?: UIColor.whiteColor;
}

- (void)blockContainerView:(BlockContainerView *)host didTapContentPoint:(CGPoint)point {
    if (!host || !_document) return;
    [self handleSingleTouchEvent:[host documentPointForContentPoint:point inView:self]];
}

- (void)blockContainerViewDidScroll:(BlockContainerView *)host {
    if (self.playbackGeometryDidChangeHandler) self.playbackGeometryDidChangeHandler();
    (void)host;
    if (_selectView.hasSelection) [_selectView refreshSelectionGeometry];
    [_searchOverlay setNeedsLayout];
    if (self.readingElements || UIAccessibilityIsVoiceOverRunning()) [self refreshAccessibilityElements];
}

- (void)blockContainerViewWillBeginDragging:(BlockContainerView *)host {
    (void)host;
    if (_selectView.hasSelection) [_selectView selectionViewportWillBeginScrolling];
}

- (void)blockContainerViewDidEndScrolling:(BlockContainerView *)host {
    (void)host;
    if (_selectView.hasSelection) [_selectView selectionViewportDidEndScrolling];
}

- (BlockContainerView *)blockContainerAtViewPoint:(CGPoint)point {
    for (BlockContainerView *host in self.blockContainers.allValues) {
        if (!host.hidden && CGRectContainsPoint(host.frame, point)) return host;
    }
    return nil;
}

- (CGPoint)selectionDocumentPointForViewPoint:(CGPoint)point {
    BlockContainerView *host = self.selectionBlockContainer ?: [self blockContainerAtViewPoint:point];
    if (host && self.selectionBlockContainer) {
        const CGRect verticalBand = CGRectInset(host.frame, 0.0, -24.0);
        if (point.y < CGRectGetMinY(verticalBand) || point.y > CGRectGetMaxY(verticalBand)) {
            host = [self blockContainerAtViewPoint:point];
        }
    }
    return host ? [host documentPointForVisiblePoint:point inView:self] : point;
}

- (BlockContainerView *)blockContainerForCurrentSelection {
    if (!_document) return nil;
    const md::SelectionUpdate update = _document->selectionUpdate();
    if (!update.active()) return nil;
    const std::string& identifier = !update.snapshot.startPosition.blockContainerId.empty()
        ? update.snapshot.startPosition.blockContainerId
        : update.snapshot.endPosition.blockContainerId;
    if (identifier.empty()) return nil;
    NSString *key = md::ValueBridge::string(identifier);
    return key.length > 0 ? self.blockContainers[key] : nil;
}

- (NSDictionary *)selectionInfoForViewPoint:(CGPoint)viewPoint {
    return @{@"point": @([self selectionDocumentPointForViewPoint:viewPoint]), @"viewPoint": @(viewPoint)};
}

- (void)stopSelectionAutoScroll {
    [self.selectionAutoScrollLink invalidate];
    self.selectionAutoScrollLink = nil;
    self.selectionAutoScrollVelocityX = 0.0;
    self.selectionAutoScrollVelocityY = 0.0;
    self.selectionVerticalScrollView = nil;
}

- (void)updateSelectionAutoScrollAtViewPoint:(CGPoint)point event:(MarklineSelectEvent)event {
    BlockContainerView *host = self.selectionBlockContainer;
    UIScrollView *scrollView = host.scrollView;
    const CGFloat maximumOffsetX = MAX(0.0, scrollView.contentSize.width - CGRectGetWidth(scrollView.bounds));
    const CGFloat edgeWidth = MIN(36.0, CGRectGetWidth(host.frame) * 0.25);
    const CGFloat minimumX = CGRectGetMinX(host.frame);
    const CGFloat maximumX = CGRectGetMaxX(host.frame);
    CGFloat velocity = 0.0;
    const BOOL insideHost = host && point.y >= CGRectGetMinY(host.frame) - 24.0 && point.y <= CGRectGetMaxY(host.frame) + 24.0 && edgeWidth > 0;
    if (insideHost && point.x < minimumX + edgeWidth && scrollView.contentOffset.x > 0.0) {
        const CGFloat strength = MIN(1.0, (minimumX + edgeWidth - point.x) / edgeWidth);
        velocity = -240.0 * strength;
    } else if (insideHost && point.x > maximumX - edgeWidth && scrollView.contentOffset.x < maximumOffsetX) {
        const CGFloat strength = MIN(1.0, (point.x - maximumX + edgeWidth) / edgeWidth);
        velocity = 240.0 * strength;
    }

    self.selectionVerticalScrollView = nil;
    self.selectionAutoScrollVelocityY = 0;
    const CGRect visible = md::Graphics2D_iOS::visibleRect(self);
    for (UIView *ancestor = self.superview; ancestor; ancestor = ancestor.superview) {
        if (![ancestor isKindOfClass:UIScrollView.class]) continue;
        UIScrollView *parent = (UIScrollView *)ancestor;
        if (!parent.scrollEnabled) continue;
        const UIEdgeInsets insets = parent.adjustedContentInset;
        const CGFloat minY = -insets.top;
        const CGFloat maxY = MAX(minY, parent.contentSize.height - parent.bounds.size.height + insets.bottom);
        const CGRect viewport = CGRectIntersection(visible, [self convertRect:UIEdgeInsetsInsetRect(parent.bounds, insets) fromView:parent]);
        if (CGRectIsEmpty(viewport) || CGRectIsNull(viewport)) continue;
        if (point.x < CGRectGetMinX(viewport) - 24 || point.x > CGRectGetMaxX(viewport) + 24) continue;
        const CGFloat edge = MIN(36, viewport.size.height * 0.25);
        CGFloat speed = 0;
        if (point.y < CGRectGetMinY(viewport) + edge && parent.contentOffset.y > minY + 0.5) speed = -240 * MIN(1, (CGRectGetMinY(viewport) + edge - point.y) / edge);
        else if (point.y > CGRectGetMaxY(viewport) - edge && parent.contentOffset.y < maxY - 0.5) speed = 240 * MIN(1, (point.y - CGRectGetMaxY(viewport) + edge) / edge);
        if (ABS(speed) < 0.5) continue;
        self.selectionVerticalScrollView = parent;
        self.selectionAutoScrollVelocityY = speed;
        CGPoint local = [parent convertPoint:point fromView:self];
        self.selectionAutoScrollViewportPoint = CGPointMake(local.x - parent.bounds.origin.x, local.y - parent.bounds.origin.y);
        break;
    }

    if (ABS(velocity) < 0.5 && ABS(self.selectionAutoScrollVelocityY) < 0.5) {
        [self stopSelectionAutoScroll];
        return;
    }

    self.selectionAutoScrollViewPoint = point;
    self.selectionAutoScrollVelocityX = velocity;
    self.selectionAutoScrollEvent = event;
    if (!self.selectionAutoScrollLink) {
        self.selectionAutoScrollLink = [CADisplayLink displayLinkWithTarget:self selector:@selector(handleSelectionAutoScroll:)];
        [self.selectionAutoScrollLink addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
    }
}

- (void)handleSelectionAutoScroll:(CADisplayLink *)displayLink {
    BlockContainerView *host = self.selectionBlockContainer;
    UIScrollView *parent = self.selectionVerticalScrollView;
    if ((!host || ABS(self.selectionAutoScrollVelocityX) < 0.5) && (!parent || ABS(self.selectionAutoScrollVelocityY) < 0.5)) {
        [self stopSelectionAutoScroll];
        return;
    }
    UIScrollView *scrollView = host.scrollView;
    const CFTimeInterval duration = displayLink.duration > 0 ? displayLink.duration : 1.0 / 60.0;
    const CGFloat maximumOffsetX = MAX(0.0, scrollView.contentSize.width - CGRectGetWidth(scrollView.bounds));
    const CGFloat nextX = MIN(MAX(0.0, scrollView.contentOffset.x + self.selectionAutoScrollVelocityX * duration), maximumOffsetX);
    BOOL moved = host && ABS(nextX - scrollView.contentOffset.x) > 0.01;
    if (host) scrollView.contentOffset = CGPointMake(nextX, scrollView.contentOffset.y);
    if (parent) {
        const UIEdgeInsets insets = parent.adjustedContentInset;
        const CGFloat minimum = -insets.top;
        const CGFloat maximum = MAX(minimum, parent.contentSize.height - parent.bounds.size.height + insets.bottom);
        const CGFloat nextY = MIN(MAX(minimum, parent.contentOffset.y + self.selectionAutoScrollVelocityY * duration), maximum);
        moved = moved || ABS(nextY - parent.contentOffset.y) > 0.01;
        parent.contentOffset = CGPointMake(parent.contentOffset.x, nextY);
        CGPoint local = CGPointMake(self.selectionAutoScrollViewportPoint.x + parent.bounds.origin.x, self.selectionAutoScrollViewportPoint.y + parent.bounds.origin.y);
        self.selectionAutoScrollViewPoint = [self convertPoint:local fromView:parent];
    }
    if (!moved) { [self stopSelectionAutoScroll]; return; }
    [self.selectView fireEvent:self.selectionAutoScrollEvent info:[self selectionInfoForViewPoint:self.selectionAutoScrollViewPoint]];
    if (_selectView.hasSelection) [self updateSelectionAutoScrollAtViewPoint:self.selectionAutoScrollViewPoint event:self.selectionAutoScrollEvent];
    else [self stopSelectionAutoScroll];
}

- (void)beginSelectionGestureAtViewPoint:(CGPoint)point preferCurrentSelectionHost:(BOOL)preferCurrentSelectionHost {
    // Stop finger-driven ancestor scrolling while retaining programmatic edge scrolling.
    if (!self.selectionAncestorPans) self.selectionAncestorPans = [NSMapTable weakToStrongObjectsMapTable];
    for (UIView *ancestor = self.superview; ancestor; ancestor = ancestor.superview) {
        if (![ancestor isKindOfClass:UIScrollView.class]) continue;
        UIScrollView *scroll = (UIScrollView *)ancestor;
        UIPanGestureRecognizer *pan = scroll.panGestureRecognizer;
        if ([self.selectionAncestorPans objectForKey:pan]) continue;
        [self.selectionAncestorPans setObject:@(pan.enabled) forKey:pan];
        pan.enabled = NO;
        if (scroll.decelerating) [scroll setContentOffset:scroll.contentOffset animated:NO];
    }

    [self stopSelectionAutoScroll];
    BlockContainerView *host = nil;
    const BOOL hasCurrentSelection = preferCurrentSelectionHost && _document && _document->selectionUpdate().active();
    if (hasCurrentSelection) host = [self blockContainerForCurrentSelection];
    else host = [self blockContainerAtViewPoint:point];
    self.selectionBlockContainer = host;
    if (host) {
        self.selectionBlockContainerWasScrollEnabled = host.scrollView.scrollEnabled;
        host.scrollView.scrollEnabled = NO;
    }
}

- (void)endSelectionGesture {
    [self stopSelectionAutoScroll];
    NSMapTable<UIPanGestureRecognizer *, NSNumber *> *pans = self.selectionAncestorPans;
    self.selectionAncestorPans = nil;
    for (UIPanGestureRecognizer *pan in pans) pan.enabled = [[pans objectForKey:pan] boolValue];
    BlockContainerView *host = self.selectionBlockContainer;
    if (host) host.scrollView.scrollEnabled = self.selectionBlockContainerWasScrollEnabled;
    self.selectionBlockContainer = nil;
}

- (void)cancelActiveSelectionInteraction {
    [self endSelectionGesture];
    self.interactionCanceled = YES;
    ++self.interactionGeneration;
    if (_selectView.hasSelection) {
        [_selectView fireEvent:MarklineSelectEventCancelSelection info:@{@"point" : @(CGPointZero), @"viewPoint" : @(CGPointZero)}];
    } else if (_document && _document->selectionUpdate().active()) {
        _document->createSelectionEvent(0.0, 0.0, 0.0, 0.0, md::SelectionPhase::Cancel, md::EventOrigin::Touch);
    }
}

- (void)setupLongPressGesture {
    _longPressGesture = [[UILongPressGestureRecognizer alloc] initWithTarget:self action:@selector(handleLongPress:)];
    _longPressGesture.delegate = (id<UIGestureRecognizerDelegate>)self;
    // A nested code/table viewport owns pan gestures. Long press must not
    // cancel or delay that native scrolling gesture.
    _longPressGesture.cancelsTouchesInView = NO;
    _longPressGesture.delaysTouchesBegan = NO;
    [self addGestureRecognizer:_longPressGesture];
}

- (void)setupTapGesture {
    _tapGesture = [[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(handleTap:)];
    _tapGesture.delegate = (id<UIGestureRecognizerDelegate>)self;
    _tapGesture.cancelsTouchesInView = NO;
    [_tapGesture requireGestureRecognizerToFail:_longPressGesture];
    [self addGestureRecognizer:_tapGesture];
}

- (void)setupSelectionPanGesture {
    _selectionPanGesture = [[UIPanGestureRecognizer alloc] initWithTarget:self action:@selector(handleSelectionPan:)];
    _selectionPanGesture.delegate = (id<UIGestureRecognizerDelegate>)self;
    _selectionPanGesture.cancelsTouchesInView = YES;
    [self addGestureRecognizer:_selectionPanGesture];
}

- (BOOL)gestureRecognizerShouldBegin:(UIGestureRecognizer *)gestureRecognizer {
    if (self.isSummaryCollapsed && gestureRecognizer != self.tapGesture) return NO;
    if (gestureRecognizer != self.selectionPanGesture) return YES;
    return _selectView && [_selectView containsSelectionHandleAtPoint:[gestureRecognizer locationInView:self]];
}

- (BOOL)isRelatedScrollPanGesture:(UIGestureRecognizer *)gestureRecognizer {
    if (![gestureRecognizer isKindOfClass:[UIPanGestureRecognizer class]]) return NO;
    UIView *scrollView = gestureRecognizer.view;
    if (![scrollView isKindOfClass:[UIScrollView class]]) return NO;
    return [self isDescendantOfView:scrollView] || [scrollView isDescendantOfView:self];
}

- (BOOL)gestureRecognizer:(UIGestureRecognizer *)gestureRecognizer
    shouldRecognizeSimultaneouslyWithGestureRecognizer:(UIGestureRecognizer *)otherGestureRecognizer {
    if (gestureRecognizer == self.tapGesture || otherGestureRecognizer == self.tapGesture) {
        UIGestureRecognizer *other = gestureRecognizer == self.tapGesture ? otherGestureRecognizer : gestureRecognizer;
        return [other isKindOfClass:[UITapGestureRecognizer class]] && [other.view isDescendantOfView:self];
    }
    if (gestureRecognizer == self.selectionPanGesture || otherGestureRecognizer == self.selectionPanGesture) {
        UIGestureRecognizer *other = gestureRecognizer == self.selectionPanGesture ? otherGestureRecognizer : gestureRecognizer;
        return [self isRelatedScrollPanGesture:other];
    }
    if (gestureRecognizer != self.longPressGesture && otherGestureRecognizer != self.longPressGesture) return NO;
    UIGestureRecognizer *other = gestureRecognizer == self.longPressGesture ? otherGestureRecognizer : gestureRecognizer;
    return [self isRelatedScrollPanGesture:other];
}

- (BOOL)gestureRecognizer:(UIGestureRecognizer *)gestureRecognizer shouldReceiveTouch:(UITouch *)touch {
    if (gestureRecognizer == self.longPressGesture || gestureRecognizer == self.selectionPanGesture) {
        for (UIView *view = touch.view; view && view != self; view = view.superview) if ([view isKindOfClass:UIControl.class]) return NO;
    }
    if (gestureRecognizer != self.tapGesture) return YES;
    if (_selectView && (touch.view == _selectView || [touch.view isDescendantOfView:_selectView])) return NO;
    for (UIView *view = touch.view; view && view != self; view = view.superview) {
        if ([view isKindOfClass:UIControl.class]) return NO;
        if ([view isKindOfClass:[BlockContainerView class]]) return NO;
    }
    return YES;
}

#pragma mark - Rect

// Only scroll overrides cross into the playback query. Unscrolled hosts use
// the immutable layout's initial viewport, including RTL and pinned gutters.
- (double)advancePlaybackProgress:(double)progress budget:(double)budget {
    return [self advancePlaybackProgress:progress budget:budget remainingBudget:nullptr];
}

- (double)advancePlaybackProgress:(double)progress budget:(double)budget remainingBudget:(double *)remaining {
    if (remaining) *remaining = 0;
    if (!_document) return 0;
    std::vector<md::PlaybackViewport> overrides;
    const auto split = _document->getBlockContainerRenderPlanSplit();
    if (split) for (const auto& block : split->containers) {
        const auto& spec = block.spec;
        BlockContainerView *host = self.blockContainers[md::ValueBridge::string(spec.identifier)];
        if (!host || host.scrollView.contentOffset.x == spec.viewport.offset.x) continue;
        const double offset = host.scrollView.contentOffset.x;
        overrides.push_back({spec.identifier, spec.frame.x + offset + spec.pinnedLeadingWidth,
            spec.frame.x + offset + spec.viewport.viewportRect.width});
    }
    return _document->advancePlaybackProgress(progress, budget, overrides, remaining);
}

// Internal playback presentation; never changes the published layout or source.
- (void)applyPlaybackTextFade:(const md::PlaybackTextFade&)fade {
    if (!self.hasPlaybackTextFade && !fade.active()) return;
    self.hasPlaybackTextFade = fade.active();
    if (_graphics) _graphics->setTextOpacity(fade.opacity());
    for (NSString *identifier in self.blockContainers) {
        BlockContainerView *host = self.blockContainers[identifier];
        const auto ranges = fade.opacity(identifier.UTF8String ?: "");
        UIView *views[] = {host.contentView, host.pinnedContentView};
        for (UIView *view : views)
            if ([view isKindOfClass:BlockContainerRenderView.class]) [(BlockContainerRenderView *)view setTextOpacity:ranges];
    }
    [self setNeedsDisplay];
}
- (CGRect)playbackOverlayRect:(CGRect)rect blockIdentifier:(NSString *)identifier {
    BlockContainerView *host = self.blockContainers[identifier];
    if (!host) return CGRectNull;
    rect.origin.x -= host.scrollView.contentOffset.x;
    rect.origin.y -= host.scrollView.contentOffset.y;
    CGRect viewport = [host.scrollView convertRect:host.scrollView.bounds toView:self];
    viewport.origin.x += host.pinnedLeadingWidth;
    viewport.size.width = MAX(0, viewport.size.width - host.pinnedLeadingWidth);
    return CGRectContainsRect(viewport, rect) ? rect : CGRectNull;
}

- (void)applyPlaybackFrame:(const md::PlaybackFrame *)frame {
    BlockContainerView *previous = self.activePlaybackHost;
    const auto split = frame && !frame->activeBlockContainerId.empty() && _document
        ? _document->getBlockContainerRenderPlanSplit() : nullptr;
    size_t index = 0;
    if (split) {
        while (index < split->containers.size() && split->containers[index].spec.identifier != frame->activeBlockContainerId) ++index;
    }
    const bool active = split && index < split->containers.size();
    BlockContainerView *host = active ? self.blockContainers[md::ValueBridge::string(frame->activeBlockContainerId)] : nil;
    if (previous && previous != host) {
        for (UIView *view : {previous.contentView, previous.pinnedContentView}) {
            if ([view isKindOfClass:BlockContainerRenderView.class])
                [(BlockContainerRenderView *)view setPlaybackBackground:nullptr foreground:nullptr clips:{} origin:CGPointZero];
        }
    }
    if (previous != host) self.activePlaybackHost = host;
    if (host) {
        const auto& spec = split->containers[index].spec;
        const auto& clips = frame->clips;
        for (bool pinned : {false, true}) {
            UIView *view = pinned ? host.pinnedContentView : host.contentView;
            if (![view isKindOfClass:BlockContainerRenderView.class]) continue;
            auto background = _document->getBlockContainerPlaybackPlan(index, pinned, md::BlockPaintLayer::Background);
            auto foreground = _document->getBlockContainerPlaybackPlan(index, pinned, md::BlockPaintLayer::Foreground);
            [(BlockContainerRenderView *)view setPlaybackBackground:background foreground:foreground
                clips:clips origin:CGPointMake(spec.frame.x, spec.frame.y)];
        }
    }
}

- (void)mountBlockContainersAfter:(const md::BlockContainerRenderPlanSplit *)previous {
    [self mountBlockContainersAfter:previous playbackHost:nil];
}

- (void)mountBlockContainersAfter:(const md::BlockContainerRenderPlanSplit *)previous playbackHost:(BlockContainerView *)host {
    if (!_document) {
        self.documentAccessibilityElements = @[];
        return;
    }
    md::BlockContainerMountTarget_iOS target(self, self.blockContainers, self, self.param.foregroundColor, previous, host);
    _document->mountBlockContainers(target);
    [self refreshSummary];
    if (_selectView) [self bringSubviewToFront:_selectView];
}

- (void)refreshAccessibilityElements {
    if (!_document) {
        self.documentAccessibilityElements = @[];
        return;
    }
    const auto publication = _document->presentationSnapshot();
    if (self.readingPublication.lock() != publication || !self.readingElements) {
        self.readingElements = [NSMutableDictionary dictionary];
        self.readingPublication = publication;
    }
    if (self.isSummaryCollapsed) {
        MarklineAccessibilityElement *preview = [self readingElementForIdentity:@"markline.summary.preview"];
        preview.accessibilityLabel = _summaryInfo.text.empty() ? @"Document preview" : [[NSString alloc] initWithBytes:_summaryInfo.text.data() length:_summaryInfo.text.size() encoding:NSUTF8StringEncoding];
        preview.accessibilityTraits = UIAccessibilityTraitStaticText;
        preview.accessibilityFrameInContainerSpace = CGRectMake(0, 0, self.bounds.size.width, self.summaryContentHeight);
        MarklineAccessibilityElement *toggle = [self summaryAccessibilityElement];
        self.documentAccessibilityElements = toggle ? @[preview, toggle] : @[preview];
        return;
    }
    const md::AccessibilitySnapshot snapshot = _document->getAccessibilitySnapshot();
    NSMutableArray<MarklineAccessibilityElement *> *elements = [NSMutableArray array];
    for (const md::AccessibilityNode& node : snapshot.nodes) {
        NSString *hostIdentifier = node.blockContainerId.empty() ? nil : md::ValueBridge::string(node.blockContainerId);
        BlockContainerView *blockContainer = hostIdentifier ? self.blockContainers[hostIdentifier] : nil;
        if (node.role == md::AccessibilityRole::Code && blockContainer.codeCopyButton && !blockContainer.codeCopyButton.hidden) {
            MarklineAccessibilityElement *copy = [self readingElementForIdentity:[@"markline.copy." stringByAppendingString:hostIdentifier]];
            copy.nativeButton = blockContainer.codeCopyButton;
            copy.nativeButton.isAccessibilityElement = NO;
            copy.accessibilityLabel = @"Copy complete code";
            copy.accessibilityTraits = UIAccessibilityTraitButton;
            const CGFloat width = MIN(56, blockContainer.bounds.size.width);
            copy.accessibilityFrameInContainerSpace = CGRectMake(CGRectGetMaxX(blockContainer.frame) - width, blockContainer.frame.origin.y, width, blockContainer.codeHeaderHeight);
            if (width > 0 && blockContainer.codeHeaderHeight > 0) [elements addObject:copy];
        }
        if (node.label.empty() || node.rect.width <= 0.0 || node.rect.height <= 0.0) continue;
        CGRect frame = CGRectMake(node.rect.x, node.rect.y, node.rect.width, node.rect.height);
        if (!node.blockContainerId.empty()) {
            NSString *identifier = md::ValueBridge::string(node.blockContainerId);
            BlockContainerView *host = self.blockContainers[identifier];
            if (!host) continue;
            frame = CGRectOffset(frame, -host.scrollView.contentOffset.x, -host.scrollView.contentOffset.y);
            frame = CGRectIntersection(frame, UIEdgeInsetsInsetRect(host.frame, UIEdgeInsetsMake(host.codeHeaderHeight, host.pinnedLeadingWidth, 0, 0)));
            if (CGRectIsNull(frame) || CGRectIsEmpty(frame)) continue;
        }

        NSMutableArray<MarklineAccessibilityElement *> *imageRetries = [NSMutableArray array];
        if (!node.imageResourceIds.empty()) {
            NSMutableArray<UIView *> *pending = [self.subviews mutableCopy];
            while (pending.count) {
                UIView *candidate = pending.lastObject; [pending removeLastObject];
                if ([candidate isKindOfClass:ImageView_iOS.class]) {
                    ImageView_iOS *image = (ImageView_iOS *)candidate;
                    const CGRect imageFrame = [image convertRect:image.bounds toView:self];
                    const std::string source = image.sourceURL.UTF8String ?: "";
                    const bool matchesResource = std::find(node.imageResourceIds.begin(), node.imageResourceIds.end(), source) != node.imageResourceIds.end();
                    if (!image.retryButton.hidden && matchesResource && CGRectIntersectsRect(imageFrame, frame)) {
                        MarklineAccessibilityElement *retry = [self readingElementForIdentity:[NSString stringWithFormat:@"markline.retry.%d.%p", node.id, image]];
                        retry.nativeButton = image.retryButton;
                        retry.nativeButton.isAccessibilityElement = NO;
                        retry.accessibilityLabel = image.retryButton.accessibilityLabel;
                        retry.accessibilityTraits = UIAccessibilityTraitButton;
                        retry.accessibilityFrameInContainerSpace = CGRectIntersection(frame, [image.retryButton convertRect:image.retryButton.bounds toView:self]);
                        if (!CGRectIsNull(retry.accessibilityFrameInContainerSpace) && !CGRectIsEmpty(retry.accessibilityFrameInContainerSpace)) [imageRetries addObject:retry];
                    }
                }
                [pending addObjectsFromArray:candidate.subviews];
            }
            if (node.role == md::AccessibilityRole::Image && imageRetries.count) {
                [elements addObjectsFromArray:imageRetries];
                continue;
            }
        }
        MarklineAccessibilityElement *element = [self readingElementForIdentity:[NSString stringWithFormat:@"markline.node.%d", node.id]];
        element.targetIdentifier = node.targetIdentifier;
        element.supportsActivation = node.interactive && node.targetIdentifier >= 0;
        element.accessibilityLabel = md::ValueBridge::string(node.label);
        element.accessibilityFrameInContainerSpace = frame;
        element.accessibilityIdentifier = [NSString stringWithFormat:@"markline.node.%d", node.id];
        if (node.supportsAction(md::AccessibilityAction::Copy)) {
            element.readableText = element.accessibilityLabel;
            element.accessibilityCustomActions = @[[[UIAccessibilityCustomAction alloc] initWithName:@"Copy" target:element selector:@selector(performTextCopy:)]];
        }
        switch (node.role) {
            case md::AccessibilityRole::Link:
                element.accessibilityTraits = UIAccessibilityTraitLink;
                break;
            case md::AccessibilityRole::Image:
                element.accessibilityTraits = UIAccessibilityTraitImage;
                break;
            case md::AccessibilityRole::Task:
                element.accessibilityTraits = UIAccessibilityTraitButton;
                if (node.checked) element.accessibilityTraits |= UIAccessibilityTraitSelected;
                element.accessibilityValue = node.checked ? @"Checked" : @"Unchecked";
                break;
            case md::AccessibilityRole::Text:
            case md::AccessibilityRole::Paragraph:
            case md::AccessibilityRole::Heading:
            case md::AccessibilityRole::Code:
                element.accessibilityTraits = UIAccessibilityTraitStaticText;
                break;
            default:
                element.accessibilityTraits = UIAccessibilityTraitNone;
                break;
        }
        if (node.headingLevel > 0) element.accessibilityTraits |= UIAccessibilityTraitHeader;
        if (!node.imageResourceIds.empty()) element.accessibilityTraits |= UIAccessibilityTraitImage;
        [elements addObject:element];
        [elements addObjectsFromArray:imageRetries];
    }
    MarklineAccessibilityElement *toggle = [self summaryAccessibilityElement];
    if (toggle) [elements addObject:toggle];
    self.documentAccessibilityElements = elements;
}

- (MarklineAccessibilityElement *)summaryAccessibilityElement {
    if (!self.summaryButton || self.summaryButton.hidden) return nil;
    MarklineAccessibilityElement *element = [self readingElementForIdentity:@"markline.summary.toggle"];
    element.nativeButton = self.summaryButton;
    self.summaryButton.isAccessibilityElement = NO;
    element.accessibilityLabel = [self.summaryButton titleForState:UIControlStateNormal];
    element.accessibilityValue = self.isSummaryCollapsed ? @"Collapsed" : @"Expanded";
    element.accessibilityTraits = UIAccessibilityTraitButton;
    element.accessibilityFrameInContainerSpace = self.summaryButton.frame;
    return element;
}

- (NSArray *)accessibilityElements {
    [self refreshAccessibilityElements];
    return self.documentAccessibilityElements;
}

- (MarklineAccessibilityElement *)readingElementForIdentity:(NSString *)identity {
    MarklineAccessibilityElement *element = self.readingElements[identity];
    if (!element) {
        element = [[MarklineAccessibilityElement alloc] initWithAccessibilityContainer:self];
        element.marklineView = self;
        element.accessibilityIdentifier = identity;
        element.publication = _document->presentationSnapshot();
        self.readingElements[identity] = element;
    }
    return element;
}

- (void)setNeedsDisplay {
    [super setNeedsDisplay];
    [self.paintSurface setNeedsDisplay];
}

- (void)setNeedsDisplayInRect:(CGRect)rect {
    [super setNeedsDisplayInRect:rect];
    const CGRect damage = CGRectIntersection(rect, self.paintSurface.bounds);
    if (!CGRectIsEmpty(damage) && !CGRectIsNull(damage)) [self.paintSurface setNeedsDisplayInRect:damage];
}

- (void)paintDocumentInRect:(CGRect)rect {
    if (!_document) return;

    CGContextRef context = UIGraphicsGetCurrentContext();
    if (!context) return;
    CGContextClipToRect(context, md::Graphics2D_iOS::paintViewportRect(self));
    if (self.summaryLineLimit > 0 && _summaryInfo.truncated) CGContextClipToRect(context, CGRectMake(0, 0, self.bounds.size.width, self.summaryContentHeight));
    CGAffineTransform transform = CGAffineTransformTranslate(CGAffineTransformIdentity, 0.0f, self.bounds.size.height);
    transform = CGAffineTransformScale(transform, 1.0f, -1.0f);
    CGContextSetTextMatrix(context, transform);
    // The host owns background compositing. Keep the paint surface transparent
    // so text-only drawing can use a compact backing without blending it twice.

    const auto plan = _document->getMainRenderPlan();
    if (plan) {
        const auto graphics = _graphics;
        graphics->setContext(context);
        graphics->paint(plan);
        graphics->setContext(nullptr);
    }
    if (_searchOverlay) [self bringSubviewToFront:_searchOverlay];
    if (_selectView) [self bringSubviewToFront:_selectView];
    if (_summaryButton && !_summaryButton.hidden) [self bringSubviewToFront:_summaryButton];

}

- (CGSize)intrinsicContentSize {
    if (!_document) return CGSizeZero;
    return CGSizeMake(self.param.maxWidth, self.displayHeight);
}

- (CGSize)sizeThatFits:(CGSize)size {
    return [self intrinsicContentSize];
}

#pragma mark - Event

- (void)handleSelectionPan:(UIPanGestureRecognizer *)gestureRecognizer {
    const CGPoint point = [gestureRecognizer locationInView:self];
    if (gestureRecognizer.state == UIGestureRecognizerStateBegan) {
        self.capturedInteractionGeneration = self.interactionGeneration;
        self.interactionCanceled = NO;
        [self beginSelectionGestureAtViewPoint:point preferCurrentSelectionHost:YES];
        [self.selectView fireEvent:MarklineSelectEventWillModifySelection info:[self selectionInfoForViewPoint:point]];
    } else if (gestureRecognizer.state == UIGestureRecognizerStateChanged) {
        if (!self.interactionCanceled && self.capturedInteractionGeneration == self.interactionGeneration) {
            [self updateSelectionAutoScrollAtViewPoint:point event:MarklineSelectEventModifySelection];
            [self.selectView fireEvent:MarklineSelectEventModifySelection info:[self selectionInfoForViewPoint:point]];
        }
    } else if (gestureRecognizer.state == UIGestureRecognizerStateEnded) {
        if (self.interactionCanceled || self.capturedInteractionGeneration != self.interactionGeneration) {
            [self.selectView fireEvent:MarklineSelectEventCancelSelection info:[self selectionInfoForViewPoint:point]];
        } else {
            [self.selectView fireEvent:MarklineSelectEventDidModifySelection info:[self selectionInfoForViewPoint:point]];
        }
        [self endSelectionGesture];
    } else if (gestureRecognizer.state == UIGestureRecognizerStateCancelled || gestureRecognizer.state == UIGestureRecognizerStateFailed) {
        [self.selectView fireEvent:MarklineSelectEventCancelSelection info:[self selectionInfoForViewPoint:point]];
        [self endSelectionGesture];
    }
}

- (void)handleTap:(UITapGestureRecognizer *)gestureRecognizer {
    if (gestureRecognizer.state != UIGestureRecognizerStateEnded) return;
    [self handleSingleTouchEvent:[gestureRecognizer locationInView:self]];
}

- (void)handleLongPress:(UILongPressGestureRecognizer *)gestureRecognizer {
    if (self.isSummaryCollapsed) return;
    CGPoint point = [gestureRecognizer locationInView:gestureRecognizer.view];
    if (gestureRecognizer.state == UIGestureRecognizerStateBegan) {
        self.capturedInteractionGeneration = self.interactionGeneration;
        self.interactionCanceled = NO;
        [self beginSelectionGestureAtViewPoint:point preferCurrentSelectionHost:NO];
        [self bringSubviewToFront:self.selectView];
        [self.selectView fireEvent:MarklineSelectEventStartSelection info:[self selectionInfoForViewPoint:point]];
        return;
    }
    if (self.interactionCanceled || self.capturedInteractionGeneration != self.interactionGeneration) {
        if (self.selectView.hasSelection) [self.selectView fireEvent:MarklineSelectEventCancelSelection info:[self selectionInfoForViewPoint:[gestureRecognizer locationInView:self]]];
        [self endSelectionGesture];
        gestureRecognizer.enabled = NO;
        gestureRecognizer.enabled = YES;
        return;
    }
    if (gestureRecognizer.state == UIGestureRecognizerStateChanged) {
        [self updateSelectionAutoScrollAtViewPoint:point event:MarklineSelectEventChangeSelection];
        [self.selectView fireEvent:MarklineSelectEventChangeSelection info:[self selectionInfoForViewPoint:point]];
    } else if (gestureRecognizer.state == UIGestureRecognizerStateEnded) {
        [self.selectView fireEvent:MarklineSelectEventFinishSelection info:[self selectionInfoForViewPoint:point]];
        [self endSelectionGesture];
    } else if (gestureRecognizer.state == UIGestureRecognizerStateCancelled) {
        [self.selectView fireEvent:MarklineSelectEventCancelSelection info:[self selectionInfoForViewPoint:point]];
        [self endSelectionGesture];
    } else if (gestureRecognizer.state == UIGestureRecognizerStateFailed) {
        [self endSelectionGesture];
    }
}


#pragma mark - SingleTouchEvent

- (BOOL)handleSingleTouchEvent:(CGPoint)location {
    if (!_document) return NO;
    if (self.isSummaryCollapsed) { self.summaryExpanded = YES; return YES; }
    if (_selectView.hasSelection) {
        [_selectView fireEvent:MarklineSelectEventCancelSelection info:@{@"point" : @(location)}];
        [self endSelectionGesture];
        return YES;
    }
    const std::shared_ptr<const md::ActivateEvent> event = _document->createActivateEvent(location.x, location.y, md::EventOrigin::Touch);
    if (!event) return NO;

    return [self dispatchActivateEvent:event];
}

- (BOOL)activateAccessibilityTarget:(NSInteger)targetIdentifier {
    if (!_document || targetIdentifier < 0 || self.isSummaryCollapsed) return NO;
    const std::shared_ptr<const md::ActivateEvent> event = _document->createActivateEventForTarget((int)targetIdentifier, md::EventOrigin::Accessibility);
    return event ? [self dispatchActivateEvent:event] : NO;
}

- (BOOL)dispatchActivateEvent:(const std::shared_ptr<const md::ActivateEvent>&)event {
    if (!event) return NO;

    MarklineActivateEvent *platformEvent = [MarklineEventAdapter activateEventFromCore:*event];
    md::EventDisposition disposition = md::EventDisposition::Continue;
    if ([self.delegate respondsToSelector:@selector(marklineView:handleEvent:)]) {
        disposition = [MarklineEventAdapter coreDispositionFromPlatform:[self.delegate marklineView:self handleEvent:platformEvent]];
    }
    const md::DefaultActionDecision decision = _document->completeActivateEvent(*event, disposition);
    MarklineDefaultActionDecision *platformDecision = [MarklineEventAdapter decisionFromCore:decision target:platformEvent.target];
    if ([self.delegate respondsToSelector:@selector(marklineView:didResolveDefaultAction:forEvent:)]) {
        [self.delegate marklineView:self didResolveDefaultAction:platformDecision forEvent:platformEvent];
    }
    return YES;
}

#pragma mark - MarklineSelectViewDelegate

- (BOOL)selectView:(MarklineSelectView *)selectView shouldProcessSelectionEvent:(MarklineSelectEvent)event anchorPoint:(CGPoint)anchorPoint focusPoint:(CGPoint)focusPoint {
    if (!_document) return NO;
    md::SelectionPhase phase = md::SelectionPhase::Cancel;
    switch (event) {
        case MarklineSelectEventStartSelection: phase = md::SelectionPhase::Start; break;
        case MarklineSelectEventChangeSelection:
        case MarklineSelectEventModifySelection: phase = md::SelectionPhase::Change; break;
        case MarklineSelectEventFinishSelection:
        case MarklineSelectEventDidModifySelection: phase = md::SelectionPhase::End; break;
        case MarklineSelectEventCancelSelection: phase = md::SelectionPhase::Cancel; break;
        case MarklineSelectEventWillModifySelection: return YES;
    }
    const std::shared_ptr<const md::SelectionEvent> coreEvent = _document->createSelectionEvent(anchorPoint.x, anchorPoint.y, focusPoint.x, focusPoint.y, phase, md::EventOrigin::Touch);
    if (!coreEvent) return phase == md::SelectionPhase::Cancel;
    MarklineSelectionEvent *platformEvent = [MarklineEventAdapter selectionEventFromCore:*coreEvent];
    const BOOL shouldContinue = ![self.delegate respondsToSelector:@selector(marklineView:handleEvent:)] || [self.delegate marklineView:self handleEvent:platformEvent] == MarklineEventDispositionContinue;
    if (shouldContinue) [selectView applySelectionEvent:platformEvent];
    if (!shouldContinue && phase != md::SelectionPhase::Cancel) _document->createSelectionEvent(anchorPoint.x, anchorPoint.y, focusPoint.x, focusPoint.y, md::SelectionPhase::Cancel, md::EventOrigin::Touch);
    return shouldContinue;
}

- (CGRect)selectView:(MarklineSelectView *)selectView visibleRectForDocumentRect:(CGRect)rect blockContainerIdentifier:(NSString *)blockContainerIdentifier {
    (void)selectView;
    BlockContainerView *host = self.blockContainers[blockContainerIdentifier];
    if (!host) return CGRectNull;
    CGRect visible = CGRectOffset(rect, -host.scrollView.contentOffset.x, -host.scrollView.contentOffset.y);
    CGRect body = UIEdgeInsetsInsetRect(host.frame, UIEdgeInsetsMake(host.codeHeaderHeight, host.pinnedLeadingWidth, 0, 0));
    return CGRectIntersection(visible, body);
}

- (UIImage *)currentViewImageForMagnifier {
    return [self imageForMagnifierInRect:self.bounds];
}

- (UIImage *)imageForMagnifierInRect:(CGRect)rect {
    if (CGRectIsEmpty(rect) || !isfinite(rect.size.width) || !isfinite(rect.size.height)) return nil;
    const BOOL selectionWasHidden = _selectView.hidden;
    _selectView.hidden = YES;
    UIGraphicsBeginImageContextWithOptions(rect.size, NO, UIScreen.mainScreen.scale);
    CGContextTranslateCTM(UIGraphicsGetCurrentContext(), -rect.origin.x, -rect.origin.y);
    CGContextClipToRect(UIGraphicsGetCurrentContext(), rect);
    [self.layer renderInContext:UIGraphicsGetCurrentContext()];
    UIImage *snapshotImage = UIGraphicsGetImageFromCurrentImageContext();
    UIGraphicsEndImageContext();
    _selectView.hidden = selectionWasHidden;
    return snapshotImage;
}

- (void)selectView:(id)selectView didChangeState:(BOOL)isSelecting {
    if ([self.delegate respondsToSelector:@selector(marklineView:didChangeState:)]) [self.delegate marklineView:self didChangeState:isSelecting ? MarklineStateSelecting : MarklineStateNormal];
}

#pragma mark - View Components

- (MarklineSelectView *)selectView {
    if (!_selectView) {
        _selectView = [[MarklineSelectView alloc] initWithFrame:self.bounds];
        _selectView.backgroundColor = [UIColor clearColor];
        // The overlay only hit-tests its menu. All other touches continue to the
        // document or native block containers so horizontal scrolling stays native.
        _selectView.userInteractionEnabled = YES;
        _selectView.delegate = (id<MarklineSelectViewDelegate>)self;
        [self addSubview:_selectView];
    }
    _selectView.selectionActions = self.selectionActions;
    return _selectView;
}

@end
