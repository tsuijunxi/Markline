//
//  BlockContainerView.mm
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "BlockContainerView.h"
#import "BlockContainerRenderView.h"

@interface MarklineAxisScrollView : UIScrollView
@property (nonatomic) BOOL allowsHorizontalScrolling;
@property (nonatomic) BOOL allowsVerticalScrolling;
@end

@implementation MarklineAxisScrollView

- (BOOL)gestureRecognizerShouldBegin:(UIGestureRecognizer *)gestureRecognizer {
    if (gestureRecognizer != self.panGestureRecognizer) {
        return [super gestureRecognizerShouldBegin:gestureRecognizer];
    }

    const BOOL canScrollHorizontally = self.allowsHorizontalScrolling && self.contentSize.width > self.bounds.size.width + 0.5;
    const BOOL canScrollVertically = self.allowsVerticalScrolling && self.contentSize.height > self.bounds.size.height + 0.5;
    if (!canScrollHorizontally && !canScrollVertically) return NO;
    if (canScrollHorizontally && canScrollVertically) {
        return [super gestureRecognizerShouldBegin:gestureRecognizer];
    }

    UIPanGestureRecognizer *pan = (UIPanGestureRecognizer *)gestureRecognizer;
    CGPoint movement = [pan velocityInView:self];
    if (CGPointEqualToPoint(movement, CGPointZero)) {
        movement = [pan translationInView:self];
    }
    if (canScrollHorizontally) return ABS(movement.x) > ABS(movement.y);
    return ABS(movement.y) > ABS(movement.x);
}

@end

@interface BlockContainerView () <UIScrollViewDelegate>
@property (nonatomic, strong) UITapGestureRecognizer *tapGesture;
@property (nonatomic, strong, readwrite) UIScrollView *scrollView;
@property (nonatomic, strong, readwrite) UIView *contentView;
@property (nonatomic) CGSize configuredContentSize;
@property (nonatomic) BOOL hasConfiguredViewport;
@property (nonatomic, strong, readwrite) UIView *pinnedContentView;
@property (nonatomic, strong) UIView *codeHeaderView;
@property (nonatomic, strong) UILabel *codeLanguageLabel;
@property (nonatomic, strong, readwrite) UIButton *codeCopyButton;
@end

@implementation BlockContainerView

- (instancetype)initWithFrame:(CGRect)frame {
    self = [super initWithFrame:frame];
    if (!self) return nil;

    _scrollView = [[MarklineAxisScrollView alloc] initWithFrame:self.bounds];
    _scrollView.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    _scrollView.clipsToBounds = YES;
    _scrollView.showsHorizontalScrollIndicator = YES;
    _scrollView.showsVerticalScrollIndicator = YES;
    _scrollView.userInteractionEnabled = YES;
    self.userInteractionEnabled = YES;
    _scrollView.directionalLockEnabled = YES;
    _scrollView.contentInset = UIEdgeInsetsZero;
    _scrollView.scrollIndicatorInsets = UIEdgeInsetsZero;
    if (@available(iOS 11.0, *)) {
        _scrollView.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
    }
    _scrollView.delaysContentTouches = NO;
    _scrollView.canCancelContentTouches = YES;
    _scrollView.opaque = NO;
    _scrollView.backgroundColor = UIColor.clearColor;
    _scrollView.delegate = self;
    self.opaque = NO;
    self.backgroundColor = UIColor.clearColor;
    [self addSubview:_scrollView];

    _contentView = [[UIView alloc] initWithFrame:CGRectZero];
    _contentView.userInteractionEnabled = YES;
    _contentView.opaque = NO;
    _contentView.backgroundColor = UIColor.clearColor;
    [_scrollView addSubview:_contentView];

    // Tap is forwarded to the document owner; pan remains owned by
    // UIScrollView, and the parent MarklineView long-press recognizer remains
    // responsible for selection.
    _tapGesture = [[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(handleTap:)];
    _tapGesture.cancelsTouchesInView = NO;
    _tapGesture.delaysTouchesBegan = NO;
    [self addGestureRecognizer:_tapGesture];
    return self;
}

- (void)handleTap:(UITapGestureRecognizer *)gesture {
    if (gesture.state != UIGestureRecognizerStateEnded || !self.delegate) return;
    CGPoint point = [gesture locationInView:self];
    point.x += self.scrollView.contentOffset.x;
    point.y += self.scrollView.contentOffset.y;
    [self.delegate blockContainerView:self didTapContentPoint:point];
}

- (void)layoutSubviews {
    [super layoutSubviews];
    self.scrollView.frame = self.bounds;
    self.contentView.frame = (CGRect){CGPointZero, self.configuredContentSize};
    self.pinnedContentView.frame = CGRectMake(0, 0, self.pinnedLeadingWidth, self.bounds.size.height);
    self.codeHeaderView.frame = CGRectMake(0, 0, self.bounds.size.width, self.codeHeaderHeight);
    const CGFloat buttonWidth = self.codeCopyButton.hidden ? 0 : MIN(56, self.bounds.size.width);
    self.codeCopyButton.frame = CGRectMake(MAX(0, self.bounds.size.width - buttonWidth), 0, buttonWidth, self.codeHeaderHeight);
    self.codeLanguageLabel.frame = CGRectMake(MIN(8, self.bounds.size.width), 0, MAX(0, self.bounds.size.width - buttonWidth - 16), self.codeHeaderHeight);
}

- (void)configureWithContentSize:(CGSize)contentSize
                    viewportSize:(CGSize)viewportSize
      allowsHorizontalScrolling:(BOOL)allowsHorizontalScrolling
        allowsVerticalScrolling:(BOOL)allowsVerticalScrolling
                    contentOffset:(CGPoint)contentOffset {
    CGSize normalizedViewportSize = CGSizeMake(MAX(0.0, viewportSize.width), MAX(0.0, viewportSize.height));
    // The viewport is the visible window. Never collapse the content layer to
    // the window width: wide Markdown tables and code lines rely on the full
    // content width for UIScrollView to expose their overflow.
    CGSize normalizedContentSize = CGSizeMake(
        MAX(MAX(0.0, contentSize.width), normalizedViewportSize.width),
        MAX(MAX(0.0, contentSize.height), normalizedViewportSize.height));

    const BOOL preserveOffset = self.hasConfiguredViewport;
    const CGPoint requestedOffset = preserveOffset ? self.scrollView.contentOffset : contentOffset;
    MarklineAxisScrollView *axisScrollView = (MarklineAxisScrollView *)self.scrollView;
    const UIEdgeInsets indicators = UIEdgeInsetsMake(self.codeHeaderHeight, self.pinnedLeadingWidth, 0, 0);
    const CGPoint offset = [self clampedOffset:requestedOffset
                                   contentSize:normalizedContentSize
                                  viewportSize:normalizedViewportSize
                     allowsHorizontalScrolling:allowsHorizontalScrolling
                       allowsVerticalScrolling:allowsVerticalScrolling];
    // An unchanged table or code block only needs its new paint plan.
    // The mount target still updates its origin and the header independently.
    if (preserveOffset && CGSizeEqualToSize(self.configuredContentSize, normalizedContentSize) &&
        CGSizeEqualToSize(self.frame.size, normalizedViewportSize) &&
        CGRectEqualToRect(axisScrollView.frame, (CGRect){CGPointZero, normalizedViewportSize}) &&
        CGRectEqualToRect(self.contentView.frame, (CGRect){CGPointZero, normalizedContentSize}) &&
        CGSizeEqualToSize(axisScrollView.contentSize, normalizedContentSize) &&
        axisScrollView.allowsHorizontalScrolling == allowsHorizontalScrolling &&
        axisScrollView.allowsVerticalScrolling == allowsVerticalScrolling &&
        axisScrollView.scrollEnabled == (allowsHorizontalScrolling || allowsVerticalScrolling) &&
        axisScrollView.directionalLockEnabled == (allowsHorizontalScrolling && allowsVerticalScrolling) &&
        axisScrollView.alwaysBounceHorizontal == allowsHorizontalScrolling &&
        axisScrollView.alwaysBounceVertical == allowsVerticalScrolling &&
        UIEdgeInsetsEqualToEdgeInsets(axisScrollView.scrollIndicatorInsets, indicators) &&
        UIEdgeInsetsEqualToEdgeInsets(axisScrollView.contentInset, UIEdgeInsetsZero) &&
        CGPointEqualToPoint(requestedOffset, offset)) return;

    self.configuredContentSize = normalizedContentSize;
    self.hasConfiguredViewport = YES;
    self.frame = (CGRect){self.frame.origin, normalizedViewportSize};
    self.scrollView.frame = (CGRect){CGPointZero, normalizedViewportSize};
    self.contentView.frame = (CGRect){CGPointZero, normalizedContentSize};
    self.scrollView.contentSize = normalizedContentSize;
    self.scrollView.scrollEnabled = allowsHorizontalScrolling || allowsVerticalScrolling;
    axisScrollView.allowsHorizontalScrolling = allowsHorizontalScrolling;
    axisScrollView.allowsVerticalScrolling = allowsVerticalScrolling;
    self.scrollView.contentInset = UIEdgeInsetsZero;
    self.scrollView.scrollIndicatorInsets = indicators;
    self.scrollView.directionalLockEnabled = allowsHorizontalScrolling && allowsVerticalScrolling;
    self.scrollView.alwaysBounceHorizontal = allowsHorizontalScrolling;
    self.scrollView.alwaysBounceVertical = allowsVerticalScrolling;
    self.scrollView.contentOffset = offset;
}

- (void)setHostedContentView:(UIView *)contentView {
    if (contentView == self.contentView) return;

    [self.contentView removeFromSuperview];
    self.contentView = contentView;
    self.contentView.frame = (CGRect){CGPointZero, self.configuredContentSize};
    [self.scrollView addSubview:self.contentView];
    // Re-apply the content size after replacing the hosted renderer. This keeps
    // the render view wider than the viewport even when UIKit lays out the host
    // again immediately after attachment.
    self.scrollView.contentSize = self.configuredContentSize;
}

- (CGPoint)documentPointForContentPoint:(CGPoint)point inView:(UIView *)view {
    const CGPoint hostOrigin = [self convertPoint:CGPointZero toView:view];
    return CGPointMake(hostOrigin.x + point.x, hostOrigin.y + point.y);
}

- (CGPoint)documentPointForVisiblePoint:(CGPoint)point inView:(UIView *)view {
    CGPoint localPoint = [self convertPoint:point fromView:view];
    // Selection may continue after the pointer leaves the viewport. Keep the
    // projected point pinned to the visible edge; contentOffset then advances
    // it as native auto-scroll reveals more content.
    localPoint.x = MIN(MAX(self.pinnedLeadingWidth, localPoint.x), CGRectGetWidth(self.bounds));
    localPoint.y = MIN(MAX(self.codeHeaderHeight, localPoint.y), CGRectGetHeight(self.bounds));
    localPoint.x += self.scrollView.contentOffset.x;
    localPoint.y += self.scrollView.contentOffset.y;
    localPoint.x = MIN(MAX(0.0, localPoint.x), self.scrollView.contentSize.width);
    localPoint.y = MIN(MAX(0.0, localPoint.y), self.scrollView.contentSize.height);
    return [self documentPointForContentPoint:localPoint inView:view];
}

- (void)setPinnedContentView:(UIView *)contentView {
    [_pinnedContentView removeFromSuperview];
    _pinnedContentView = contentView;
    contentView.userInteractionEnabled = NO;
    contentView.clipsToBounds = YES;
    [self addSubview:contentView];
    if (self.codeHeaderView) [self bringSubviewToFront:self.codeHeaderView];
    [self setNeedsLayout];
}

- (void)configureCodeHeaderWithLanguage:(NSString *)language showsLanguage:(BOOL)showsLanguage showsCopy:(BOOL)showsCopy background:(UIColor *)background foreground:(UIColor *)foreground {
    if (!self.codeHeaderView && self.codeHeaderHeight > 0) {
        self.codeHeaderView = [[UIView alloc] init];
        self.codeHeaderView.clipsToBounds = YES;
        self.codeLanguageLabel = [[UILabel alloc] init];
        self.codeLanguageLabel.font = [UIFont systemFontOfSize:12];
        self.codeLanguageLabel.textColor = UIColor.grayColor;
        [self.codeHeaderView addSubview:self.codeLanguageLabel];
        self.codeCopyButton = [UIButton buttonWithType:UIButtonTypeSystem];
        [self.codeCopyButton setTitle:@"复制" forState:UIControlStateNormal];
        self.codeCopyButton.titleLabel.font = [UIFont systemFontOfSize:12];
        self.codeCopyButton.accessibilityLabel = @"复制完整代码";
        [self.codeCopyButton addTarget:self action:@selector(copyCode:) forControlEvents:UIControlEventTouchUpInside];
        [self.codeHeaderView addSubview:self.codeCopyButton];
        [self addSubview:self.codeHeaderView];
    }
    if (!self.codeHeaderView) return;
    NSString *title = language.length ? language : @"text";
    if (self.codeHeaderView.hidden == (self.codeHeaderHeight <= 0) &&
        self.codeLanguageLabel.hidden == !showsLanguage && self.codeCopyButton.hidden == !showsCopy &&
        [self.codeLanguageLabel.text isEqualToString:title] &&
        [self.codeHeaderView.backgroundColor isEqual:background] &&
        [self.codeLanguageLabel.textColor isEqual:foreground] &&
        [[self.codeCopyButton titleColorForState:UIControlStateNormal] isEqual:foreground]) return;
    self.codeHeaderView.hidden = self.codeHeaderHeight <= 0;
    self.codeHeaderView.backgroundColor = background;
    self.codeLanguageLabel.textColor = foreground;
    [self.codeCopyButton setTitleColor:foreground forState:UIControlStateNormal];
    self.codeLanguageLabel.hidden = !showsLanguage;
    self.codeLanguageLabel.text = title;
    self.codeCopyButton.hidden = !showsCopy;
    [self setNeedsLayout];
}

- (void)copyCode:(UIButton *)sender {
    if (self.codeHeaderView.hidden || sender.hidden) return;
    if ([self.delegate respondsToSelector:@selector(blockContainerViewDidRequestCodeCopy:)]) [self.delegate blockContainerViewDidRequestCodeCopy:self];
}

- (void)updateVisiblePaintRect {
    for (UIView *view in self.pinnedContentView ? @[self.contentView, self.pinnedContentView] : @[self.contentView]) {
        if ([view isKindOfClass:BlockContainerRenderView.class]) [(BlockContainerRenderView *)view updateVisiblePaintRect];
        else [view setNeedsDisplay];
    }
}

- (void)scrollViewDidScroll:(UIScrollView *)scrollView {
    [self updateVisiblePaintRect];
    if ([self.delegate respondsToSelector:@selector(blockContainerViewDidScroll:)]) {
        [self.delegate blockContainerViewDidScroll:self];
    }
}

- (void)scrollViewWillBeginDragging:(UIScrollView *)scrollView {
    (void)scrollView;
    if ([self.delegate respondsToSelector:@selector(blockContainerViewWillBeginDragging:)]) [self.delegate blockContainerViewWillBeginDragging:self];
}

- (void)scrollViewDidEndDragging:(UIScrollView *)scrollView willDecelerate:(BOOL)decelerate {
    (void)scrollView;
    if (!decelerate && [self.delegate respondsToSelector:@selector(blockContainerViewDidEndScrolling:)]) [self.delegate blockContainerViewDidEndScrolling:self];
}

- (void)scrollViewDidEndDecelerating:(UIScrollView *)scrollView {
    (void)scrollView;
    if ([self.delegate respondsToSelector:@selector(blockContainerViewDidEndScrolling:)]) [self.delegate blockContainerViewDidEndScrolling:self];
}

- (CGPoint)clampedOffset:(CGPoint)offset
             contentSize:(CGSize)contentSize
            viewportSize:(CGSize)viewportSize
   allowsHorizontalScrolling:(BOOL)allowsHorizontalScrolling
     allowsVerticalScrolling:(BOOL)allowsVerticalScrolling {
    CGFloat maxX = allowsHorizontalScrolling ? MAX(0.0, contentSize.width - viewportSize.width) : 0.0;
    CGFloat maxY = allowsVerticalScrolling ? MAX(0.0, contentSize.height - viewportSize.height) : 0.0;
    return CGPointMake(MIN(MAX(0.0, offset.x), maxX), MIN(MAX(0.0, offset.y), maxY));
}

@end
