//
//  BlockContainerRenderView.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#import <UIKit/UIKit.h>

#ifdef __cplusplus
#include "RenderPlan.h"
#include "GlyphRunPaint.h"
#include <memory>

@interface BlockContainerRenderView : UIView
@property (nonatomic) CGFloat pinnedLeadingInset;
@property (nonatomic) CGFloat headerInset;
@property (nonatomic, strong) UIColor *foregroundColor;

/// Requests painting only when the scroll-clipped local viewport changes.
- (void)updateVisiblePaintRect;

/// Keeps chrome static while only the foreground layer's mask advances.
- (void)setPlaybackBackground:(std::shared_ptr<const md::RenderPlan>)background
                  foreground:(std::shared_ptr<const md::RenderPlan>)foreground
                       clips:(const std::vector<md::FrameRect>&)clips origin:(CGPoint)origin;

- (void)setTextOpacity:(const std::vector<md::GlyphOpacityRange>&)ranges;

- (void)setRenderPlan:(std::shared_ptr<const md::RenderPlan>)renderPlan;

- (void)setRenderPlan:(std::shared_ptr<const md::RenderPlan>)renderPlan preservingPlayback:(BOOL)preserve;

@end
#endif
