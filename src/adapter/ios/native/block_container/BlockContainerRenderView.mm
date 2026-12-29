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
    std::shared_ptr<const md::RenderPlan> _renderPlan;
    std::shared_ptr<md::Graphics2D_iOS> _graphics;
    std::shared_ptr<const md::RenderPlan> _playbackBackground;
    BlockContainerRenderView *_playbackForeground;
    CAShapeLayer *_playbackMask;
    CGRect _lastVisiblePaintRect;
    BOOL _hasTextOpacity;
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
    if (_renderPlan == renderPlan) return;
    [self setPlaybackBackground:nullptr foreground:nullptr clips:{} origin:CGPointZero];
    const auto previous = _renderPlan;
    _renderPlan = std::move(renderPlan);
    if (previous && _renderPlan) {
        const md::FrameRect damage = _renderPlan->damageFrom(*previous);
        const CGRect dirty = CGRectIntersection(_paintSurface.bounds,
            CGRectMake(damage.x, damage.y, damage.width, damage.height));
        if (!CGRectIsEmpty(dirty)) [_paintSurface setNeedsDisplayInRect:dirty];
    } else {
        [_paintSurface setNeedsDisplay];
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
        [_paintSurface setNeedsDisplay];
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
        const auto previous = _playbackBackground;
        _playbackBackground = std::move(background);
        if (previous) {
            const auto damage = _playbackBackground->damageFrom(*previous);
            const auto dirty = CGRectIntersection(_paintSurface.bounds,
                CGRectMake(damage.x, damage.y, damage.width, damage.height));
            if (!CGRectIsEmpty(dirty)) [_paintSurface setNeedsDisplayInRect:dirty];
        } else {
            [_paintSurface setNeedsDisplay];
        }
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
    [self updateVisiblePaintRect];
}

- (void)paintVisibleContent {
    if (!_renderPlan || CGRectIsEmpty(_lastVisiblePaintRect)) return;

    CGContextRef context = UIGraphicsGetCurrentContext();
    if (!context) return;
    CGContextClipToRect(context, _lastVisiblePaintRect);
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
