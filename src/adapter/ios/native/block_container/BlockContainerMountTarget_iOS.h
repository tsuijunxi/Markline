//
//  BlockContainerMountTarget_iOS.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#import "BlockContainerView.h"
#import "BlockContainerRenderView.h"
#include "BlockContainerMountSpec.h"

#ifdef __cplusplus
namespace md {

class BlockContainerMountTarget_iOS final : public BlockContainerMountTarget {
public:
    BlockContainerMountTarget_iOS(UIView *owner, NSMutableDictionary<NSString *, BlockContainerView *> *hosts, id<BlockContainerViewDelegate> delegate, UIColor *foreground,
                                  const BlockContainerRenderPlanSplit *previous = nullptr, BlockContainerView *playbackHost = nil);

    void beginMount(size_t hostCount) override;
    void mountContainer(size_t index, const BlockContainerMountSpec& spec, const std::shared_ptr<const RenderPlan>& renderPlan, const std::shared_ptr<const RenderPlan>& pinnedPlan) override;
    void endMount() override;

private:
    void attachRenderPlan(BlockContainerView *host, const std::shared_ptr<const RenderPlan>& renderPlan) const;
    void configure(BlockContainerView *host, const BlockContainerMountSpec& spec) const;

    __unsafe_unretained UIView *owner_;
    __unsafe_unretained NSMutableDictionary<NSString *, BlockContainerView *> *hosts_;
    __unsafe_unretained id<BlockContainerViewDelegate> delegate_;
    NSMutableSet<NSString *> *activeIdentifiers_;
    UIColor *foreground_;
    const BlockContainerRenderPlanSplit *previous_;
    BlockContainerView *playbackHost_;
    NSArray<UIView *> *subviews_;
    size_t orderedPrefix_ = 0;
};

} // namespace md
#endif
