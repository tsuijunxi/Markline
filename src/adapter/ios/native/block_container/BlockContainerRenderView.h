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
#include <memory>

@interface BlockContainerRenderView : UIView
@property (nonatomic) CGFloat pinnedLeadingInset;
@property (nonatomic) CGFloat headerInset;
@property (nonatomic, strong) UIColor *foregroundColor;

- (void)setRenderPlan:(std::shared_ptr<const md::RenderPlan>)renderPlan;

@end
#endif
