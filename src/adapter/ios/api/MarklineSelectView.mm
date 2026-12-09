//
//  MarklineSelectView.mm
//  Markline
//
//  Created by tsuijunxi on 2026/7/27.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MarklineSelectView.h"
#import "MarklineMagnifierView.h"
#import "MarklineSelectMenuView.h"
#import <QuartzCore/QuartzCore.h>


#define MAGNIFYVIEW_TAG_ID 9527

@interface MarklineSelectView () <MarklineSelectMenuViewDelegate>
@property (nonatomic, assign) CGPoint anchorPoint;
@property (nonatomic, assign) CGPoint focusPoint;
@property (nonatomic, assign) CGPoint fixedPoint;
@property (nonatomic, copy) NSString *selectedText;
@property (nonatomic, assign) BOOL selectionActive;
@property (nonatomic, assign) BOOL canModify;
@property (nonatomic, assign) BOOL didMoved;
@property (nonatomic, assign) BOOL selectionBackward;
@property (nonatomic, assign) BOOL hasStartCaret;
@property (nonatomic, assign) BOOL hasEndCaret;
@property (nonatomic, assign) CGRect startCaretRect;
@property (nonatomic, assign) CGRect endCaretRect;
@property (nonatomic, assign) MarklineSelectEvent event;
@property (nonatomic, strong) MarklineSelectionSnapshot *selectionSnapshot;
@property (nonatomic, strong) MarklineMagnifierView * magnifier;
@property (nonatomic, strong) MarklineSelectMenuView *menuView;
@property (nonatomic, strong) CAShapeLayer *caretLayer;
@property (nonatomic, strong) CAShapeLayer *dotLayer;
@end

@implementation MarklineSelectView

+ (Class)layerClass { return CAShapeLayer.class; }

- (UIView *)hitTest:(CGPoint)point withEvent:(UIEvent *)event {
    if (self.hidden || self.alpha < 0.01 || !self.userInteractionEnabled) return nil;
    if (_menuView && !_menuView.hidden) {
        CGPoint menuPoint = [_menuView convertPoint:point fromView:self];
        UIView *hit = [_menuView hitTest:menuPoint withEvent:event];
        if (hit) return hit;
    }
    return nil;
}

- (instancetype)initWithFrame:(CGRect)frame context:(NSDictionary *)context {
    if (self = [super initWithFrame:frame]) {
    }
    return self;
}


// Selection geometry remains in document coordinates; vector layers avoid a
// full-document bitmap when a very long message is selected.
- (void)setNeedsDisplay {
    [super setNeedsDisplay];
    if (!self.caretLayer) {
        self.caretLayer = [CAShapeLayer layer];
        self.dotLayer = [CAShapeLayer layer];
        [self.layer insertSublayer:self.caretLayer atIndex:0];
        [self.layer insertSublayer:self.dotLayer above:self.caretLayer];
    }
    UIColor *baseColor = [UIColor colorWithRed:0x35/255.f green:0x72/255.f blue:0xAE/255.f alpha:1];
    CGMutablePathRef background = CGPathCreateMutable(), carets = CGPathCreateMutable(), dots = CGPathCreateMutable();
    for (NSValue *value in self.rects) CGPathAddRect(background, nullptr, value.CGRectValue);
    if (self.rects.count && self.hasStartCaret) {
        const CGFloat x = CGRectGetMidX(self.startCaretRect);
        CGPathAddRect(carets, nullptr, CGRectMake(x - 1, CGRectGetMinY(self.startCaretRect), 2, CGRectGetHeight(self.startCaretRect)));
        CGPathAddEllipseInRect(dots, nullptr, CGRectMake(x - 4, CGRectGetMinY(self.startCaretRect) - 7, 8, 8));
    }
    if (self.rects.count && self.hasEndCaret) {
        const CGFloat x = CGRectGetMidX(self.endCaretRect);
        CGPathAddRect(carets, nullptr, CGRectMake(x - 1, CGRectGetMinY(self.endCaretRect), 2, CGRectGetHeight(self.endCaretRect)));
        CGPathAddEllipseInRect(dots, nullptr, CGRectMake(x - 4, CGRectGetMaxY(self.endCaretRect) - 1, 8, 8));
    }
    [CATransaction begin]; [CATransaction setDisableActions:YES];
    ((CAShapeLayer *)self.layer).fillColor = [baseColor colorWithAlphaComponent:0.3].CGColor;
    ((CAShapeLayer *)self.layer).path = background;
    self.caretLayer.frame = self.bounds;
    self.caretLayer.fillColor = [baseColor colorWithAlphaComponent:0.8].CGColor;
    self.caretLayer.path = carets;
    self.dotLayer.frame = self.bounds;
    self.dotLayer.fillColor = baseColor.CGColor;
    self.dotLayer.path = dots;
    [CATransaction commit];
    CGPathRelease(background); CGPathRelease(carets); CGPathRelease(dots);
}

- (void)drawSelectedRects:(NSArray<NSValue *> *)rects backgroundRect:(NSArray<NSValue *> *)bgrects {
    self.rects = rects;
    [self setNeedsDisplay];
}

- (void)cancelSelection {
    _event = MarklineSelectEventCancelSelection;
    self.selectionActive = NO;
    self.canModify = NO;
    self.didMoved = NO;
    self.selectedText = @"";
    self.selectionSnapshot = nil;
    self.rects = @[];
    self.hasStartCaret = NO;
    self.hasEndCaret = NO;
    self.startCaretRect = CGRectNull;
    self.endCaretRect = CGRectNull;
    [self hideMagnifierView];
    [_menuView hide];
    [self setNeedsDisplay];
}

- (void)applySelectionEvent:(MarklineSelectionEvent *)event {
    self.selectionSnapshot = event.snapshot;
}

- (void)showSelectionEvent:(MarklineSelectionEvent *)event {
    self.anchorPoint = event.anchorPoint;
    self.focusPoint = event.focusPoint;
    self.selectionSnapshot = event.snapshot;
    self.selectionActive = YES;
    _event = MarklineSelectEventFinishSelection;
    [self refreshSelectionGeometry];
    [self setMenuBarHidden:NO];
}

- (BOOL)isSelecting {
    return _event == MarklineSelectEventStartSelection || _event == MarklineSelectEventChangeSelection || _event == MarklineSelectEventWillModifySelection ||
    _event == MarklineSelectEventModifySelection;
}

- (BOOL)hasSelection {
    return self.selectionActive;
}

- (BOOL)containsSelectionHandleAtPoint:(CGPoint)point {
    if (!self.selectionActive) return NO;
    const CGRect start = CGRectInset(self.startCaretRect, -16.0, -16.0);
    const CGRect end = CGRectInset(self.endCaretRect, -16.0, -16.0);
    return (self.hasStartCaret && CGRectContainsPoint(start, point)) || (self.hasEndCaret && CGRectContainsPoint(end, point));
}

- (void)selectionViewportWillBeginScrolling {
    [self hideMagnifierView];
    [self setMenuBarHidden:YES];
}

- (void)selectionViewportDidEndScrolling {
    if (!self.selectionActive) return;
    [self refreshSelectionGeometry];
    [self setMenuBarHidden:NO];
}

- (void)fireEvent:(MarklineSelectEvent)event info:(NSDictionary *)info {
    CGPoint point = [info[@"point"] CGPointValue];
    CGPoint viewPoint = info[@"viewPoint"] ? [info[@"viewPoint"] CGPointValue] : point;
    CGPoint anchorPoint = self.anchorPoint;
    CGPoint focusPoint = point;
    if (event == MarklineSelectEventStartSelection) anchorPoint = point;
    if (event == MarklineSelectEventModifySelection && self.canModify) anchorPoint = self.fixedPoint;
    if (event != MarklineSelectEventWillModifySelection && [self.delegate respondsToSelector:@selector(selectView:shouldProcessSelectionEvent:anchorPoint:focusPoint:)]) {
        const BOOL shouldProcess = [self.delegate selectView:self shouldProcessSelectionEvent:event anchorPoint:anchorPoint focusPoint:focusPoint];
        if (!shouldProcess) {
            [self cancelSelection];
            if ([self.delegate respondsToSelector:@selector(selectView:didChangeState:)]) [self.delegate selectView:self didChangeState:NO];
            return;
        }
    }
    _event = event;
    if ([self.delegate respondsToSelector:@selector(selectView:didChangeState:)]) {
        [self.delegate selectView:self didChangeState:self.isSelecting];
    }
    switch (event) {
        case MarklineSelectEventStartSelection: {
            [self handleStartSelectionEvent:point];
            break;
        }
        case MarklineSelectEventChangeSelection: {
            [self handleChangeSelectionEvent:point viewPoint:viewPoint];
            break;
        }
        case MarklineSelectEventFinishSelection: {
            [self handleFinishSelectionEvent:point];
            break;
        }
        case MarklineSelectEventWillModifySelection: {
            [self handleWillModifySelectionEvent:viewPoint];
            break;
        }
        case MarklineSelectEventModifySelection: {
            [self handleModifySelectionEvent:point viewPoint:viewPoint];
            
            break;
        }
        case MarklineSelectEventDidModifySelection: {
            [self handleDidModifySelectionEvent:point];
            break;
        }
        case MarklineSelectEventCancelSelection: {
            [self handleCancelSelectionEvent:point];
            break;
        }
    }
}

#pragma mark - Event Handler

- (void)handleStartSelectionEvent:(CGPoint)point {
    self.anchorPoint = point;
    self.focusPoint = point;
    [self refreshSelectionGeometry];
    [self setMenuBarHidden:YES];
}

- (void)handleChangeSelectionEvent:(CGPoint)point viewPoint:(CGPoint)viewPoint {
    self.focusPoint = point;
    [self refreshSelectionGeometry];
    [self setMagnifierViewAtPoint:viewPoint];
    [self setMenuBarHidden:YES];
}

- (void)handleFinishSelectionEvent:(CGPoint)point {
    self.focusPoint = point;
    [self refreshSelectionGeometry];
    [self hideMagnifierView];
    [self setMenuBarHidden:NO];
}

- (void)handleWillModifySelectionEvent:(CGPoint)point {
    if (![self containsSelectionHandleAtPoint:point]) {
        self.canModify = NO;
        return;
    }
    const CGRect startRect = CGRectInset(self.startCaretRect, -16.0, -16.0);
    const CGRect endRect = CGRectInset(self.endCaretRect, -16.0, -16.0);
    BOOL hitStart = self.hasStartCaret && CGRectContainsPoint(startRect, point);
    BOOL hitEnd = self.hasEndCaret && CGRectContainsPoint(endRect, point);
    if (hitStart && hitEnd) {
        const CGFloat startDistance = hypot(point.x - CGRectGetMidX(self.startCaretRect), point.y - CGRectGetMidY(self.startCaretRect));
        const CGFloat endDistance = hypot(point.x - CGRectGetMidX(self.endCaretRect), point.y - CGRectGetMidY(self.endCaretRect));
        hitStart = startDistance <= endDistance;
        hitEnd = !hitStart;
    }
    if (hitStart) {
        self.fixedPoint = self.selectionBackward ? self.anchorPoint : self.focusPoint;
        self.canModify = YES;
    } else if (hitEnd) {
        self.fixedPoint = self.selectionBackward ? self.focusPoint : self.anchorPoint;
        self.canModify = YES;
    } else {
        self.canModify = NO;
    }
    self.didMoved = NO;
}

- (void)handleModifySelectionEvent:(CGPoint)point viewPoint:(CGPoint)viewPoint {
    self.didMoved = YES;
    if (!self.canModify) return;
    self.anchorPoint = self.fixedPoint;
    [self handleChangeSelectionEvent:point viewPoint:viewPoint];
}

- (void)handleDidModifySelectionEvent:(CGPoint)point {
    if (self.didMoved) {
        [self hideMagnifierView];
        [self setMenuBarHidden:NO];
    } else {
        [self fireEvent:MarklineSelectEventCancelSelection info:@{@"point" : @(point)}];
    }
}

- (void)handleCancelSelectionEvent:(CGPoint)point {
    [self cancelSelection];
    [self setMenuBarHidden:YES];
}

- (void)refreshSelectionGeometry {
    if (!self.selectionSnapshot || (!self.selectionActive && _event != MarklineSelectEventStartSelection)) return;
    const BOOL menuWasVisible = _menuView && !_menuView.hidden;
    MarklineSelectionSnapshot *selection = self.selectionSnapshot;
    if (selection.sourceRange.location == NSNotFound) {
        [self cancelSelection];
        if ([self.delegate respondsToSelector:@selector(selectView:didChangeState:)]) [self.delegate selectView:self didChangeState:NO];
        return;
    }
    NSMutableArray<NSValue *> *rects = [NSMutableArray arrayWithCapacity:selection.fragments.count];
    for (MarklineSelectionRect *fragment in selection.fragments) {
        CGRect rect = fragment.rect;
        if (fragment.blockContainerIdentifier.length > 0 && [self.delegate respondsToSelector:@selector(selectView:visibleRectForDocumentRect:blockContainerIdentifier:)]) {
            rect = [self.delegate selectView:self visibleRectForDocumentRect:rect blockContainerIdentifier:fragment.blockContainerIdentifier];
        }
        if (!CGRectIsNull(rect) && !CGRectIsEmpty(rect)) [rects addObject:@(rect)];
    }
    const auto visibleCaretRect = ^CGRect(MarklineSelectionPosition *position) {
        if (position.sourceOffset < 0) return CGRectNull;
        CGRect rect = position.caretRect.rect;
        if (position.blockContainerIdentifier.length > 0 && [self.delegate respondsToSelector:@selector(selectView:visibleRectForDocumentRect:blockContainerIdentifier:)]) {
            rect = [self.delegate selectView:self visibleRectForDocumentRect:rect blockContainerIdentifier:position.blockContainerIdentifier];
        }
        return rect;
    };
    self.startCaretRect = visibleCaretRect(selection.startPosition);
    self.endCaretRect = visibleCaretRect(selection.endPosition);
    self.hasStartCaret = !CGRectIsNull(self.startCaretRect) && !CGRectIsEmpty(self.startCaretRect);
    self.hasEndCaret = !CGRectIsNull(self.endCaretRect) && !CGRectIsEmpty(self.endCaretRect);
    self.selectionBackward = selection.isBackward;
    self.selectionActive = YES;
    self.selectedText = selection.selectedText;
    [self drawSelectedRects:rects backgroundRect:@[]];
    if (rects.count == 0) [_menuView hide];
    else if (menuWasVisible) [self setMenuBarHidden:NO];
}


#pragma mark - Private function


- (void)setMagnifierViewAtPoint:(CGPoint)point {
    MarklineMagnifierView *magnifier = self.magnifier;
    magnifier.hidden = YES;
    const CGRect sourceRect = CGRectMake(point.x - 50, point.y - 50, 100, 100);
    const BOOL cropped = [self.delegate respondsToSelector:@selector(imageForMagnifierInRect:)];
    magnifier.sourceImage = cropped ? [self.delegate imageForMagnifierInRect:sourceRect] : [self.delegate currentViewImageForMagnifier];
    magnifier.sourceOrigin = cropped ? sourceRect.origin : CGPointZero;
    if (!magnifier.sourceImage) return;

    const CGFloat radius = CGRectGetWidth(magnifier.bounds) * 0.5;
    const CGFloat edgeInset = 4.0;
    const CGFloat verticalOffset = radius + 28.0;
    const CGRect viewport = [self.delegate respondsToSelector:@selector(selectionViewportRectForSelectView:)] ? [self.delegate selectionViewportRectForSelectView:self] : self.bounds;
    CGFloat centerX = MIN(MAX(point.x, CGRectGetMinX(viewport) + radius + edgeInset), CGRectGetMaxX(viewport) - radius - edgeInset);
    CGFloat centerY = point.y - verticalOffset;
    if (centerY - radius < CGRectGetMinY(viewport) + edgeInset) centerY = point.y + verticalOffset;
    centerY = MIN(MAX(centerY, CGRectGetMinY(viewport) + radius + edgeInset), CGRectGetMaxY(viewport) - radius - edgeInset);
    magnifier.center = CGPointMake(centerX, centerY);
    magnifier.contentPoint = point;
    magnifier.hidden = NO;
    [magnifier setNeedsDisplay];
}

- (MarklineMagnifierView *)magnifier {
    if (!_magnifier) {
        _magnifier = [[MarklineMagnifierView alloc] initWithFrame:CGRectMake(0, 0, 100, 100)];
        _magnifier.tag = MAGNIFYVIEW_TAG_ID;
        _magnifier.hidden = YES;
        [self addSubview:_magnifier];
    }
    return _magnifier;
}

- (MarklineSelectMenuView *)menuView {
    if (!_menuView) {
        _menuView = [[MarklineSelectMenuView alloc] initWithFrame:CGRectZero];
        _menuView.delegate = (id<MarklineSelectMenuViewDelegate>)self;
        [self addSubview:_menuView];
    }
    return _menuView;
}

- (void)hideMagnifierView {
    self.magnifier.hidden = YES;
}

- (void)setMenuBarHidden:(BOOL)isHidden {
    if (isHidden) {
        [_menuView hide];
    } else {
        if (self.rects.count == 0) return;
        CGRect bound = CGRectNull;
        for (NSValue *value in self.rects) bound = CGRectUnion(bound, value.CGRectValue);
        if (CGRectIsNull(bound) || CGRectIsEmpty(bound)) return;
        CGRect viewport = [self.delegate respondsToSelector:@selector(selectionViewportRectForSelectView:)] ? [self.delegate selectionViewportRectForSelectView:self] : self.bounds;
        bound = CGRectIntersection(bound, viewport);
        if (CGRectIsNull(bound) || CGRectIsEmpty(bound)) { [_menuView hide]; return; }
        self.menuView.selectionActions = self.selectionActions;
        [self.menuView showAtRect:bound withinRect:viewport animated:YES];
    }
}

#pragma mark - MarklineSelectMenuViewDelegate
- (void)didSelectAction:(NSString *)identifier {
    if ([self.delegate respondsToSelector:@selector(selectView:didInvokeAction:)]) [self.delegate selectView:self didInvokeAction:identifier];
}

@end
