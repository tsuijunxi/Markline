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

@interface BlockContainerRenderView () {
    std::shared_ptr<const md::RenderPlan> _renderPlan;
    std::shared_ptr<md::Graphics2D_iOS> _graphics;
    std::shared_ptr<const md::RenderPlan> _playbackBackground;
    BlockContainerRenderView *_playbackForeground;
    CAShapeLayer *_playbackMask;
    CGRect _lastVisiblePaintRect;
    BOOL _hasVisiblePaintRect;
    BOOL _hasTextOpacity;
}
@end

@implementation BlockContainerRenderView

- (instancetype)initWithFrame:(CGRect)frame {
    self = [super initWithFrame:frame];
    if (!self) return nil;
    self.contentMode = UIViewContentModeRedraw;
    self.opaque = NO;
    self.backgroundColor = UIColor.clearColor;
    _graphics = std::make_shared<md::Graphics2D_iOS>();
    _graphics->parentView = self;
    self.foregroundColor = UIColor.blackColor;
    return self;
}

- (void)setTextOpacity:(const std::vector<md::GlyphOpacityRange>&)ranges {
    if (!_hasTextOpacity && ranges.empty()) return;
    _hasTextOpacity = !ranges.empty(); _graphics->setTextOpacity(ranges);
    [_playbackForeground setTextOpacity:ranges]; [self setNeedsDisplay];
}
- (void)setForegroundColor:(UIColor *)foregroundColor {
    if ([_foregroundColor isEqual:foregroundColor]) return;
    _foregroundColor = foregroundColor;
    _playbackForeground.foregroundColor = foregroundColor;
    _graphics->setColor(md::ValueBridge::color(foregroundColor ?: UIColor.blackColor));
    [self setNeedsDisplay];
}

- (void)setRenderPlan:(std::shared_ptr<const md::RenderPlan>)renderPlan {
    if (_renderPlan == renderPlan) return;
    [self setPlaybackBackground:nullptr foreground:nullptr clips:{} origin:CGPointZero];
    const auto previous = _renderPlan;
    _renderPlan = std::move(renderPlan);
    if (previous && _renderPlan) {
        const md::FrameRect damage = _renderPlan->damageFrom(*previous);
        if (damage.width > 0.0 && damage.height > 0.0) [self setNeedsDisplayInRect:CGRectMake(damage.x, damage.y, damage.width, damage.height)];
    } else {
        [self setNeedsDisplay];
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
        [self setNeedsDisplay];
        return;
    }
    if (!_playbackForeground) {
        _playbackForeground = [[BlockContainerRenderView alloc] initWithFrame:self.bounds];
        _playbackForeground.userInteractionEnabled = NO;
        _playbackForeground.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
        _playbackMask = [CAShapeLayer layer];
        _playbackForeground.layer.mask = _playbackMask;
        [self addSubview:_playbackForeground];
    }
    if (_playbackBackground != background) {
        _playbackBackground = std::move(background);
        [self setNeedsDisplay];
    }
    _playbackForeground.foregroundColor = self.foregroundColor;
    _playbackForeground.pinnedLeadingInset = self.pinnedLeadingInset;
    _playbackForeground.headerInset = self.headerInset;
    [_playbackForeground setRenderPlan:foreground];
    CGMutablePathRef path = CGPathCreateMutable();
    for (const auto& rect : clips) CGPathAddRect(path, nullptr, CGRectMake(rect.x - origin.x, rect.y - origin.y, rect.width, rect.height));
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    _playbackMask.path = path;
    [CATransaction commit];
    CGPathRelease(path);
}

- (void)updateVisiblePaintRect {
    [_playbackForeground updateVisiblePaintRect];
    const CGRect visible = self.hidden ? CGRectZero : md::Graphics2D_iOS::paintViewportRect(self);
    if (_hasVisiblePaintRect && CGRectEqualToRect(visible, _lastVisiblePaintRect)) return;
    _hasVisiblePaintRect = YES;
    _lastVisiblePaintRect = visible;
    // Scroll clipping can change without any change to the plan. Keep newly
    // exposed pixels current, but do not dirty offscreen or unchanged layers.
    if (!CGRectIsEmpty(visible) && !CGRectIsNull(visible)) [self setNeedsDisplayInRect:visible];
    else self.layer.contents = nil; // Drop offscreen pixels without scheduling an empty draw.
}

- (void)drawRect:(CGRect)rect {
    if (!_renderPlan) return;

    CGContextRef context = UIGraphicsGetCurrentContext();
    if (!context) return;
    CGContextClipToRect(context, md::Graphics2D_iOS::paintViewportRect(self));
    if (self.pinnedLeadingInset > 0 || self.headerInset > 0) {
        // Playback inserts a foreground layer between this renderer and the
        // scrolling host; keep the pinned gutter in viewport coordinates.
        UIView *scroll = self.superview;
        while (scroll && ![scroll isKindOfClass:UIScrollView.class]) scroll = scroll.superview;
        const CGFloat offsetX = scroll ? scroll.bounds.origin.x : 0;
        CGContextClipToRect(context, CGRectMake(offsetX + self.pinnedLeadingInset, self.headerInset,
            MAX(0, self.bounds.size.width - offsetX - self.pinnedLeadingInset), MAX(0, self.bounds.size.height - self.headerInset)));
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
