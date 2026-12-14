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

@interface BlockContainerRenderView () {
    std::shared_ptr<const md::RenderPlan> _renderPlan;
    std::shared_ptr<md::Graphics2D_iOS> _graphics;
    CGRect _lastVisiblePaintRect;
    BOOL _hasVisiblePaintRect;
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

- (void)setForegroundColor:(UIColor *)foregroundColor {
    if ([_foregroundColor isEqual:foregroundColor]) return;
    _foregroundColor = foregroundColor;
    _graphics->setColor(md::ValueBridge::color(foregroundColor ?: UIColor.blackColor));
    [self setNeedsDisplay];
}

- (void)setRenderPlan:(std::shared_ptr<const md::RenderPlan>)renderPlan {
    const auto previous = _renderPlan;
    _renderPlan = std::move(renderPlan);
    if (previous && _renderPlan) {
        const md::FrameRect damage = _renderPlan->damageFrom(*previous);
        if (damage.width > 0.0 && damage.height > 0.0) [self setNeedsDisplayInRect:CGRectMake(damage.x, damage.y, damage.width, damage.height)];
    } else {
        [self setNeedsDisplay];
    }
}

- (void)updateVisiblePaintRect {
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
        const CGFloat offsetX = [self.superview isKindOfClass:UIScrollView.class] ? self.superview.bounds.origin.x : 0;
        CGContextClipToRect(context, CGRectMake(offsetX + self.pinnedLeadingInset, self.headerInset,
            MAX(0, self.bounds.size.width - offsetX - self.pinnedLeadingInset), MAX(0, self.bounds.size.height - self.headerInset)));
    }

    CGAffineTransform transform = CGAffineTransformIdentity;
    transform = CGAffineTransformTranslate(transform, 0.0, self.bounds.size.height);
    transform = CGAffineTransformScale(transform, 1.0, -1.0);
    CGContextSetTextMatrix(context, transform);
    const auto graphics = _graphics;
    graphics->setContext(context);
    graphics->paint(_renderPlan);
    graphics->setContext(nullptr);
}

@end
