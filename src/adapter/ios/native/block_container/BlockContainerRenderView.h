#pragma once

#import <UIKit/UIKit.h>

#ifdef __cplusplus
#include "RenderPlan.h"
#include <memory>

@interface BlockContainerRenderView : UIView
@property (nonatomic) CGFloat pinnedLeadingInset;
@property (nonatomic) CGFloat headerInset;

- (void)setRenderPlan:(std::shared_ptr<const md::RenderPlan>)renderPlan;

@end
#endif
