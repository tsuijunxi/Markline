//
//  BlockContainerRenderView.mm
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "BlockContainerRenderView.h"

#import "Graphics2D_iOS.h"
#import "ValueBridge.h"
#import <QuartzCore/QuartzCore.h>

// The scroll host owns full content geometry. Only the visible child allocates pixels.
@interface MarklineBlockPaintView : UIView
@property (nonatomic, weak) BlockContainerRenderView *renderer;
@end

@interface BlockContainerRenderView () {
    MarklineBlockPaintView *_paintSurface;
    UIView *_solidBackground;
    std::shared_ptr<const md::RenderPlan> _renderPlan;
    std::shared_ptr<md::Graphics2D_iOS> _graphics;
    std::shared_ptr<const md::RenderPlan> _playbackBackground;
    BlockContainerRenderView *_playbackForeground;
    CAShapeLayer *_playbackMask;
    CGRect _lastVisiblePaintRect;
    BOOL _hasTextOpacity;
    CGFloat _foregroundRight;
}
- (void)paintVisibleContent;
@end

@implementation MarklineBlockPaintView
- (void)drawRect:(CGRect)rect {
    [self.renderer paintVisibleContent];
}
@end

@implementation BlockContainerRenderView

- (instancetype)initWithFrame:(CGRect)frame {
    self = [super initWithFrame:frame];
    if (!self) return nil;
    _paintSurface = [[MarklineBlockPaintView alloc] initWithFrame:CGRectZero];
    _paintSurface.renderer = self;
    _paintSurface.opaque = NO;
    _paintSurface.userInteractionEnabled = NO;
    [self addSubview:_paintSurface];
    self.opaque = NO;
    self.backgroundColor = UIColor.clearColor;
    _graphics = std::make_shared<md::Graphics2D_iOS>();
    _graphics->parentView = self;
    self.foregroundColor = UIColor.blackColor;
    return self;
}

- (void)setNeedsDisplay {
    [super setNeedsDisplay];
    [_paintSurface setNeedsDisplay];
}

- (void)setTextOpacity:(const std::vector<md::GlyphOpacityRange>&)ranges {
    if (!_hasTextOpacity && ranges.empty()) return;
    _hasTextOpacity = !ranges.empty(); _graphics->setTextOpacity(ranges);
    [_playbackForeground setTextOpacity:ranges]; [_paintSurface setNeedsDisplay];
}
- (void)setForegroundColor:(UIColor *)foregroundColor {
    if ([_foregroundColor isEqual:foregroundColor]) return;
    _foregroundColor = foregroundColor;
    _playbackForeground.foregroundColor = foregroundColor;
    _graphics->setColor(md::ValueBridge::color(foregroundColor ?: UIColor.blackColor));
    [_paintSurface setNeedsDisplay];
}

- (void)setRenderPlan:(std::shared_ptr<const md::RenderPlan>)renderPlan {
    [self setRenderPlan:std::move(renderPlan) preservingPlayback:NO];
}

- (void)setRenderPlan:(std::shared_ptr<const md::RenderPlan>)renderPlan preservingPlayback:(BOOL)preserve {
    if (preserve && renderPlan && _playbackForeground) {
        // The complete plan is dormant until playback ends. Compare only the
        // background and foreground actually on screen when the frame arrives.
        _renderPlan = std::move(renderPlan);
        return;
    }
    [self setPlaybackBackground:nullptr foreground:nullptr clips:{} origin:CGPointZero];
    if (_renderPlan == renderPlan) return;
    const auto previous = std::move(_renderPlan);
    _renderPlan = std::move(renderPlan);
    [self invalidatePlan:_renderPlan previous:previous];
}

- (void)invalidatePlan:(const std::shared_ptr<const md::RenderPlan>&)plan
              previous:(const std::shared_ptr<const md::RenderPlan>&)previous {
    if (!plan || !previous || _hasTextOpacity ||
        !plan->compatiblePaintInputs(*previous)) {
        [_paintSurface setNeedsDisplay];
        return;
    }
    const auto damage = plan->damageFrom(*previous);
    const CGRect dirty = CGRectIntersection(_paintSurface.bounds,
        CGRectMake(damage.x, damage.y, damage.width, damage.height));
    if (!CGRectIsEmpty(dirty)) [_paintSurface setNeedsDisplayInRect:dirty];
}

- (void)setForegroundPlan:(const std::shared_ptr<const md::RenderPlan>&)plan {
    if (_renderPlan == plan) return;
    // Only the scrolling foreground has a pinned gutter. The background and
    // mask still cover the full block, including whitespace after short lines.
    md::FrameRect ink;
    const CGFloat right = self.pinnedLeadingInset > 0 && plan->indexedPaintBounds(ink)
        ? ceil(ink.x + ink.width) : 0;
    [self setRenderPlan:plan];
    if (_foregroundRight != right) {
        _foregroundRight = right;
        // A line can get wider or narrower without a viewport change.
        [self updateVisiblePaintRect];
    }
}

- (void)setPlaybackBackground:(std::shared_ptr<const md::RenderPlan>)background
                  foreground:(std::shared_ptr<const md::RenderPlan>)foreground
                       clips:(const std::vector<md::FrameRect>&)clips origin:(CGPoint)origin {
    if (!background || !foreground) {
        if (!_playbackForeground) return;
        [_playbackForeground removeFromSuperview];
        _playbackForeground = nil;
        _playbackMask = nil;
        _playbackBackground.reset();
        if (_solidBackground) [self updateCodeBackground];
        [_paintSurface setNeedsDisplay];
        return;
    }
    if (!_playbackForeground) {
        _playbackForeground = [[BlockContainerRenderView alloc] initWithFrame:self.bounds];
        _playbackForeground.userInteractionEnabled = NO;
        // Keep fractional block geometry exact; UIKit autoresizing rounds to pixels.
        _playbackForeground.autoresizingMask = UIViewAutoresizingNone;
        _playbackMask = [CAShapeLayer layer];
        _playbackForeground.layer.mask = _playbackMask;
        [self addSubview:_playbackForeground];
    }
    // Autoresizing rounds to device pixels. Restore the exact block bounds
    // used for a fresh foreground before computing damage and the text matrix.
    if (!CGRectEqualToRect(_playbackForeground.frame, self.bounds)) {
        _playbackForeground.frame = self.bounds;
    }
    if (_playbackBackground != background) {
        const auto previous = _playbackBackground;
        _playbackBackground = std::move(background);
        [self updateCodeBackground];
        if (!_solidBackground) [self invalidatePlan:_playbackBackground previous:previous];
    }
    _playbackForeground.foregroundColor = self.foregroundColor;
    _playbackForeground.pinnedLeadingInset = self.pinnedLeadingInset;
    _playbackForeground.headerInset = self.headerInset;
    [_playbackForeground setForegroundPlan:foreground];
    CGMutablePathRef path = CGPathCreateMutable();
    for (const auto& rect : clips) CGPathAddRect(path, nullptr, CGRectMake(rect.x - origin.x, rect.y - origin.y, rect.width, rect.height));
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    _playbackMask.path = path;
    [CATransaction commit];
    CGPathRelease(path);
}

// A short block would switch from a color layer back to a bitmap as
// soon as playback advances. Reserve the extra layer for tall blocks.
- (BOOL)exceedsScrollViewport {
    const CGFloat height = self.bounds.size.height;
    for (UIView *view = self.superview; view; view = view.superview) {
        if (![view isKindOfClass:UIScrollView.class] || !view.clipsToBounds) continue;
        const CGFloat viewport = view.bounds.size.height;
        if (viewport > 0 && height > viewport) return YES;
    }
    return NO;
}

// A solid code background has no glyphs, decorations or attachments.
// Let Core Animation composite its color without a viewport-sized bitmap.
- (void)updateCodeBackground {
    UIColor *color = nil;
    if (_playbackBackground && _playbackBackground->commands.size() == 1 &&
        !_graphics->hasMountedViews() && _playbackBackground->validationForPaint().ready()) {
        const auto& command = _playbackBackground->commands.publishedAt(0);
        const auto& payload = command.payload;
        if (command.type == md::FrameRenderCommandType::DrawContainer && command.frameType == md::FrameTypeCode &&
            payload.semantic == md::RenderSemantic::CodeBlock && !payload.platformView && !payload.resourceSizing &&
            std::dynamic_pointer_cast<md::Color_iOS>(payload.backgroundColor) && [self exceedsScrollViewport]) {
            UIColor *fill = md::ValueBridge::color(payload.backgroundColor);
            if (CGColorGetAlpha(fill.CGColor) == 1) color = fill;
        }
    }
    if (!color && !_solidBackground) return;
    if (!color) {
        [_solidBackground removeFromSuperview];
        _solidBackground = nil;
    } else {
        if (!_solidBackground) {
            _solidBackground = [[UIView alloc] initWithFrame:CGRectZero];
            _solidBackground.userInteractionEnabled = NO;
            _solidBackground.isAccessibilityElement = NO;
            [self insertSubview:_solidBackground belowSubview:_paintSurface];
            _paintSurface.hidden = YES;
            _paintSurface.layer.contents = nil;
        }
        [UIView performWithoutAnimation:^{ self->_solidBackground.backgroundColor = color; }];
    }
    if (!color) _lastVisiblePaintRect = CGRectNull;
    [self updateVisiblePaintRect];
}

// Keep the pinned gutter and header out of both background paths.
- (CGRect)contentClip {
    if (self.pinnedLeadingInset <= 0 && self.headerInset <= 0) return self.bounds;
    UIView *scroll = self.superview;
    while (scroll && ![scroll isKindOfClass:UIScrollView.class]) scroll = scroll.superview;
    const CGFloat left = scroll.bounds.origin.x + self.pinnedLeadingInset;
    return CGRectMake(left, self.headerInset, MAX(0, self.bounds.size.width - left),
                      MAX(0, self.bounds.size.height - self.headerInset));
}

- (void)updateVisiblePaintRect {
    [_playbackForeground updateVisiblePaintRect];
    CGRect visible = self.hidden ? CGRectZero : md::Graphics2D_iOS::paintViewportRect(self);
    if (_foregroundRight > 0 && !CGRectIsEmpty(visible)) {
        // Round outwards in block coordinates. Keep the existing vertical
        // extent and text matrix, including subpixel line positions.
        const CGFloat left = MAX(CGRectGetMinX(visible), floor(self.pinnedLeadingInset));
        const CGFloat right = MIN(CGRectGetMaxX(visible), _foregroundRight);
        visible = CGRectMake(left, visible.origin.y, MAX(0, right - left), visible.size.height);
    }
    if (_solidBackground) {
        const auto& r = _playbackBackground->commands.publishedAt(0).payload.visibleRect;
        CGRect rect = CGRectIntersection(CGRectMake(r.x, r.y, r.width, r.height), CGRectIntersection(visible, [self contentClip]));
        if (CGRectIsEmpty(rect)) rect = CGRectZero;
        if (!CGRectEqualToRect(rect, _solidBackground.frame)) {
            [UIView performWithoutAnimation:^{ self->_solidBackground.frame = rect; }];
        }
        _lastVisiblePaintRect = visible;
        return;
    }
    if (CGRectEqualToRect(visible, _lastVisiblePaintRect)) return;
    _lastVisiblePaintRect = visible;
    if (CGRectIsEmpty(visible)) {
        _paintSurface.hidden = YES;
        _paintSurface.layer.contents = nil;
        _paintSurface.frame = CGRectZero;
        return;
    }
    // Equal frame and bounds origins keep damage and glyphs in block coordinates.
    const CGFloat scale = self.contentScaleFactor;
    const CGRect pixels = CGRectIntegral(CGRectApplyAffineTransform(visible, CGAffineTransformMakeScale(scale, scale)));
    const CGRect rect = CGRectIntersection(self.bounds,
        CGRectApplyAffineTransform(pixels, CGAffineTransformMakeScale(1 / scale, 1 / scale)));
    [UIView performWithoutAnimation:^{
        self->_paintSurface.frame = rect;
        self->_paintSurface.bounds = rect;
        self->_paintSurface.hidden = NO;
    }];
    [_paintSurface setNeedsDisplay];
}

- (void)layoutSubviews {
    [super layoutSubviews];
    if (_playbackForeground && !CGRectEqualToRect(_playbackForeground.frame, self.bounds)) {
        _playbackForeground.frame = self.bounds;
    }
    [self updateVisiblePaintRect];
}

- (void)paintVisibleContent {
    if (_solidBackground || !_renderPlan || CGRectIsEmpty(_lastVisiblePaintRect)) return;

    CGContextRef context = UIGraphicsGetCurrentContext();
    if (!context) return;
    CGContextClipToRect(context, _lastVisiblePaintRect);
    if (self.pinnedLeadingInset > 0 || self.headerInset > 0) {
        CGContextClipToRect(context, [self contentClip]);
    }

    CGAffineTransform transform = CGAffineTransformIdentity;
    transform = CGAffineTransformTranslate(transform, 0.0, self.bounds.size.height);
    transform = CGAffineTransformScale(transform, 1.0, -1.0);
    CGContextSetTextMatrix(context, transform);
    const auto graphics = _graphics;
    graphics->setContext(context);
    graphics->paint(_playbackBackground ? _playbackBackground : _renderPlan);
    graphics->setContext(nullptr);
}

@end
