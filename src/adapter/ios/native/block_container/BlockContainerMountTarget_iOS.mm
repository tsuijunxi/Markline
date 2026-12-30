//
//  BlockContainerMountTarget_iOS.mm
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "BlockContainerMountTarget_iOS.h"
#import "ValueBridge.h"

namespace md {

BlockContainerMountTarget_iOS::BlockContainerMountTarget_iOS(UIView *owner, NSMutableDictionary<NSString *, BlockContainerView *> *hosts, id<BlockContainerViewDelegate> delegate, UIColor *foreground,
                                                            const BlockContainerRenderPlanSplit *previous, BlockContainerView *playbackHost)
    : owner_(owner), hosts_(hosts), delegate_(delegate), activeIdentifiers_([NSMutableSet set]), foreground_(foreground), previous_(previous), playbackHost_(playbackHost) {}

void BlockContainerMountTarget_iOS::beginMount(size_t hostCount) {
    // Existing hosts must remain above other content in document order.
    subviews_ = hostCount ? owner_.subviews : nil;
    orderedPrefix_ = hosts_.count <= subviews_.count ? hosts_.count : 0;
    [activeIdentifiers_ removeAllObjects];
}

void BlockContainerMountTarget_iOS::mountContainer(size_t index, const BlockContainerMountSpec& spec, const std::shared_ptr<const RenderPlan>& renderPlan, const std::shared_ptr<const RenderPlan>& pinnedPlan) {
    NSString *identifier = ValueBridge::string(spec.identifier);
    if (!identifier.length || !spec.ready() || !renderPlan || renderPlan->empty()) {
        if (identifier.length) {
            [hosts_[identifier] removeFromSuperview];
            [hosts_ removeObjectForKey:identifier];
        }
        return;
    }

    [activeIdentifiers_ addObject:identifier];
    BlockContainerView *host = hosts_[identifier];
    if (!host) {
        host = [[BlockContainerView alloc] initWithFrame:CGRectZero];
        hosts_[identifier] = host;
        [owner_ addSubview:host];
    }
    if (index >= orderedPrefix_ || subviews_[subviews_.count - orderedPrefix_ + index] != host) {
        orderedPrefix_ = 0;
        [owner_ bringSubviewToFront:host];
    }
    const auto *old = previous_ && index < previous_->containers.size() ? &previous_->containers[index].spec : nullptr;
    const bool stable = old && old->identifier == spec.identifier && host.delegate == delegate_ &&
        old->frame.width == spec.frame.width && old->frame.height == spec.frame.height &&
        old->viewport.contentRect.width == spec.viewport.contentRect.width &&
        old->viewport.contentRect.height == spec.viewport.contentRect.height &&
        old->viewport.horizontallyScrollable() == spec.viewport.horizontallyScrollable() &&
        old->viewport.verticallyScrollable() == spec.viewport.verticallyScrollable() &&
        old->pinnedLeadingWidth == spec.pinnedLeadingWidth && old->headerHeight == spec.headerHeight;
    if (stable) {
        const CGRect frame = CGRectMake(spec.frame.x, spec.frame.y, spec.frame.width, spec.frame.height);
        if (!CGRectEqualToRect(host.frame, frame)) host.frame = frame;
    } else {
        host.delegate = delegate_;
        configure(host, spec);
    }
    // Always switch ownership to this publication, even if pixels are unchanged.
    attachRenderPlan(host, renderPlan);
    BlockContainerRenderView *pinnedView = [host.pinnedContentView isKindOfClass:BlockContainerRenderView.class] ? (BlockContainerRenderView *)host.pinnedContentView : nil;
    if (spec.pinnedLeadingWidth > 0 && pinnedPlan && !pinnedPlan->empty()) {
        if (!pinnedView) {
            pinnedView = [[BlockContainerRenderView alloc] initWithFrame:CGRectZero];
            [host setPinnedContentView:pinnedView];
        }
        pinnedView.hidden = NO;
        // The pinned host is resized later by layoutSubviews. Recreate its
        // mask on resize to avoid accumulating UIKit pixel-rounding offsets.
        const BOOL preserve = host == playbackHost_ && old && old->identifier == spec.identifier &&
            old->pinnedLeadingWidth == spec.pinnedLeadingWidth && old->headerHeight == spec.headerHeight &&
            old->viewport.viewportRect.height == spec.viewport.viewportRect.height;
        [pinnedView setRenderPlan:pinnedPlan preservingPlayback:preserve];
    } else {
        [pinnedView setRenderPlan:nullptr];
        pinnedView.hidden = YES;
    }
    // A block may move while its size and the outer viewport stay unchanged.
    if (old && (old->frame.x != spec.frame.x || old->frame.y != spec.frame.y)) [host updateVisiblePaintRect];
    if (stable && spec.headerHeight == 0) return;
    UIColor *background = nil;
    for (size_t i = 0; i < renderPlan->commands.size(); ++i) {
        const auto& command = renderPlan->commands.publishedAt(i);
        if (command.frameType == FrameTypeCode) { background = ValueBridge::color(command.payload.backgroundColor); break; }
    }
    [host configureCodeHeaderWithLanguage:ValueBridge::string(spec.codeLanguage) showsLanguage:spec.showsCodeLanguage showsCopy:spec.showsCodeCopyButton
        background:background ?: [UIColor colorWithRed:223.0 / 255 green:226.0 / 255 blue:229.0 / 255 alpha:1] foreground:foreground_];
    ((BlockContainerRenderView *)host.contentView).foregroundColor = foreground_;
    pinnedView.foregroundColor = foreground_;
}

void BlockContainerMountTarget_iOS::endMount() {
    for (NSString *identifier in [hosts_.allKeys copy]) {
        if (![activeIdentifiers_ containsObject:identifier]) {
            [hosts_[identifier] removeFromSuperview];
            [hosts_ removeObjectForKey:identifier];
        }
    }
}

void BlockContainerMountTarget_iOS::attachRenderPlan(BlockContainerView *host, const std::shared_ptr<const RenderPlan>& renderPlan) const {
    if (!host || !renderPlan) return;

    BlockContainerRenderView *renderView = nil;
    if ([host.contentView isKindOfClass:[BlockContainerRenderView class]]) {
        renderView = (BlockContainerRenderView *)host.contentView;
    } else {
        renderView = [[BlockContainerRenderView alloc] initWithFrame:CGRectZero];
        [host setHostedContentView:renderView];
    }
    const BOOL clippingChanged = renderView.pinnedLeadingInset != host.pinnedLeadingWidth || renderView.headerInset != host.codeHeaderHeight;
    [renderView setRenderPlan:renderPlan preservingPlayback:host == playbackHost_ && !clippingChanged];
    renderView.pinnedLeadingInset = host.pinnedLeadingWidth;
    renderView.headerInset = host.codeHeaderHeight;
    if (clippingChanged) [renderView setNeedsDisplay];
}

void BlockContainerMountTarget_iOS::configure(BlockContainerView *host, const BlockContainerMountSpec& spec) const {
    if (!host || !spec.ready()) return;
    if (host.pinnedLeadingWidth != spec.pinnedLeadingWidth || host.codeHeaderHeight != spec.headerHeight) {
        host.pinnedLeadingWidth = spec.pinnedLeadingWidth;
        host.codeHeaderHeight = spec.headerHeight;
        [host setNeedsLayout];
    }

    const bool allowsHorizontalScrolling = spec.viewport.horizontallyScrollable();
    const bool allowsVerticalScrolling = spec.viewport.verticallyScrollable();
    // UIKit can begin a vertical pan whenever contentSize.height exceeds the
    // viewport, even when the logical viewport says Y is clipped. Keep the
    // native content height equal to the viewport for horizontal-only hosts.
    const CGFloat viewportWidth = spec.viewport.viewportRect.width;
    const CGFloat viewportHeight = spec.viewport.viewportRect.height;
    const CGFloat contentWidth = MAX(spec.viewport.contentRect.width, viewportWidth);
    const CGFloat contentHeight = allowsVerticalScrolling ? MAX(spec.viewport.contentRect.height, viewportHeight) : viewportHeight;
    [host configureWithContentSize:CGSizeMake(contentWidth, contentHeight)
                      viewportSize:CGSizeMake(viewportWidth, viewportHeight)
        allowsHorizontalScrolling:allowsHorizontalScrolling
          allowsVerticalScrolling:allowsVerticalScrolling
                      contentOffset:CGPointMake(spec.viewport.offset.x, spec.viewport.offset.y)];
    const CGRect frame = CGRectMake(spec.frame.x, spec.frame.y, spec.viewport.viewportRect.width, spec.viewport.viewportRect.height);
    if (!CGRectEqualToRect(host.frame, frame)) host.frame = frame;
}

} // namespace md
