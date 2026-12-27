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

BlockContainerMountTarget_iOS::BlockContainerMountTarget_iOS(UIView *owner, NSMutableDictionary<NSString *, BlockContainerView *> *hosts, id<BlockContainerViewDelegate> delegate, UIColor *foreground)
    : owner_(owner), hosts_(hosts), delegate_(delegate), activeIdentifiers_([NSMutableSet set]), foreground_(foreground) {}

void BlockContainerMountTarget_iOS::beginMount(size_t hostCount) {
    (void)hostCount;
    [activeIdentifiers_ removeAllObjects];
}

void BlockContainerMountTarget_iOS::mountContainer(size_t index, const BlockContainerMountSpec& spec, const std::shared_ptr<const RenderPlan>& renderPlan, const std::shared_ptr<const RenderPlan>& pinnedPlan) {
    (void)index;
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
    [owner_ bringSubviewToFront:host];
    host.delegate = delegate_;
    configure(host, spec);
    attachRenderPlan(host, renderPlan);
    BlockContainerRenderView *pinnedView = [host.pinnedContentView isKindOfClass:BlockContainerRenderView.class] ? (BlockContainerRenderView *)host.pinnedContentView : nil;
    if (spec.pinnedLeadingWidth > 0 && pinnedPlan && !pinnedPlan->empty()) {
        if (!pinnedView) {
            pinnedView = [[BlockContainerRenderView alloc] initWithFrame:CGRectZero];
            [host setPinnedContentView:pinnedView];
        }
        pinnedView.hidden = NO;
        [pinnedView setRenderPlan:pinnedPlan];
    } else {
        [pinnedView setRenderPlan:nullptr];
        pinnedView.hidden = YES;
    }
    UIColor *background = nil;
    for (const auto& command : renderPlan->commands) {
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
    [renderView setRenderPlan:renderPlan];
    const BOOL clippingChanged = renderView.pinnedLeadingInset != host.pinnedLeadingWidth || renderView.headerInset != host.codeHeaderHeight;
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
