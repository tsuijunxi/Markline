//
//  BlockContainerMountSpec.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "BlockContainerMountSpec.h"
#include "RenderSnapshot.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>

namespace md {

namespace {

bool positiveRect(const FrameRect& rect) {
    return rect.width > 0.0 && rect.height > 0.0;
}

bool finiteRect(const FrameRect& rect) {
    return std::isfinite(rect.x) && std::isfinite(rect.y) && std::isfinite(rect.width) && std::isfinite(rect.height);
}

BlockContainerMountSpec makeMountSpec(const BlockContainerPlacement& placement) {
    BlockContainerMountSpec spec;
    spec.kind = placement.kind;
    spec.frame = placement.viewport;
    spec.identifier = placement.identifier;
    spec.pinnedLeadingWidth = std::max(0.0, std::min(placement.pinnedLeadingWidth, spec.frame.width));
    spec.headerHeight = std::max(0.0, std::min(placement.headerHeight, spec.frame.height));
    spec.showsCodeLanguage = placement.showsCodeLanguage;
    spec.showsCodeCopyButton = placement.showsCodeCopyButton;
    spec.codeLanguage = placement.codeLanguage;
    spec.codeTextStorage = placement.codeTextStorage;
    const double contentWidth = std::max(spec.frame.width, placement.content.width);
    const double initialOffsetX = placement.rightToLeft ? std::max(0.0, contentWidth - spec.frame.width) : 0.0;
    spec.viewport = BlockViewport::build(contentWidth, std::max(spec.frame.height, placement.content.height), spec.frame.width, spec.frame.height, BlockOverflowMode::Scroll, BlockOverflowMode::Clip, initialOffsetX, 0.0);
    return spec;
}

RenderPlan emptyPlanLike(const RenderPlan& source) {
    RenderPlan result;
    result.layoutWidth = source.layoutWidth;
    result.fontSize = source.fontSize;
    result.fontName = source.fontName;
    result.documentGeneration = source.documentGeneration;
    result.usesRenderTree = source.usesRenderTree;
    result.requiresFallback = source.requiresFallback;
    result.publicationOutcome = source.publicationOutcome;
    result.publicationReceipt = source.publicationReceipt;
    result.sourceRenderSnapshot = source.sourceRenderSnapshot;
    return result;
}

void appendCommand(RenderPlan& plan, FrameRenderCommand command) {
    if (command.canRenderDirectly()) ++plan.directCommandCount;
    plan.commands.push_back(std::move(command));
}

}

bool BlockContainerMountSpec::ready() const {
    return !identifier.empty() && finiteRect(frame) && positiveRect(frame) && viewport.viewportRect.width > 0.0 && viewport.viewportRect.height > 0.0 && viewport.contentRect.width > 0.0 && viewport.contentRect.height > 0.0;
}

namespace {

void translateCommandToHost(FrameRenderCommand& command, const FrameRect& hostFrame) {
    command.payload.rect.x -= hostFrame.x;
    command.payload.rect.y -= hostFrame.y;
    command.payload.visibleRect.x -= hostFrame.x;
    command.payload.visibleRect.y -= hostFrame.y;
    command.payload.visibleRect = command.payload.rect;
    command.payload.clippedByViewport = false;
    command.payload.baseline -= hostFrame.y;
    if (!command.payload.retainedGlyphRun) return;
    command.payload.glyphOffsetX -= hostFrame.x;
    command.payload.glyphOffsetY -= hostFrame.y;
}

// Emit any pinned copy and leave the scrolling command in host coordinates.
bool prepareLocal(BlockContainerRenderPlan& host, FrameRenderCommand& local) {
    translateCommandToHost(local, host.spec.frame);
    if (host.spec.pinnedLeadingWidth > 0) {
        if (local.payload.semantic == RenderSemantic::CodeLineNumber) {
            appendCommand(host.pinnedPlan, std::move(local));
            return false;
        } else if (local.frameType == FrameTypeCode && local.payload.semantic == RenderSemantic::CodeBlock) {
            FrameRenderCommand background = local;
            background.payload.rect.width = host.spec.pinnedLeadingWidth;
            background.payload.visibleRect = background.payload.rect;
            appendCommand(host.pinnedPlan, std::move(background));
        }
    }
    return true;
}

} // namespace

std::shared_ptr<const BlockContainerRenderPlanSplit> BlockContainerPlanner::buildSplit(const RenderPlan& metadata, const BlockContainerRenderPlanSplit* previous) {
    if (!metadata.sourceRenderSnapshot || metadata.blockContainerPlacements.empty() || !metadata.commands.empty()) return {};
    auto split = std::make_shared<BlockContainerRenderPlanSplit>();
    split->mainPlan = emptyPlanLike(metadata);
    const size_t count = metadata.blockContainerPlacements.size();
    split->containers.reserve(count);
    std::unordered_map<std::string, size_t> index;
    index.reserve(count);
    for (const auto& placement : metadata.blockContainerPlacements) {
        if (placement.kind == BlockContainerKind::None ||
            !index.emplace(placement.identifier, split->containers.size()).second) return {};
        split->containers.emplace_back();
        auto& host = split->containers.back();
        host.spec = makeMountSpec(placement);
        if (!host.spec.ready()) return {};
        host.renderPlan = emptyPlanLike(metadata);
        host.pinnedPlan = emptyPlanLike(metadata);
        host.pinnedPlan.layoutWidth = host.spec.pinnedLeadingWidth;
        host.renderPlan.layoutWidth = host.spec.viewport.contentRect.width;
    }

    // Count destinations before allocating command buffers. Fragments stay in
    // original paint order, including pinned copies of code backgrounds.
    struct Counts { size_t scrolling = 0, pinned = 0; };
    std::vector<Counts> sizes(count);
    const auto& items = metadata.sourceRenderSnapshot->fragments();
    std::vector<size_t> routes;
    routes.reserve(items.size());
    size_t mainCount = 0;
    for (const auto& item : items) {
        const auto it = item.blockContainerId().empty() ? index.end() : index.find(item.blockContainerId());
        if (it == index.end()) {
            ++mainCount;
            routes.push_back(count);
            continue;
        }
        const auto i = it->second;
        routes.push_back(i);
        const bool pinned = split->containers[i].spec.pinnedLeadingWidth > 0;
        if (pinned && item.semantic == RenderSemantic::CodeLineNumber) {
            ++sizes[i].pinned;
        } else {
            ++sizes[i].scrolling;
            if (pinned && item.type == FrameTypeCode && item.semantic == RenderSemantic::CodeBlock) ++sizes[i].pinned;
        }
    }
    const auto reserve = [](RenderCommandBuffer& buffer, size_t n) {
        if (n >= RenderCommandBuffer::pagingThreshold) buffer.startPages(n);
        else buffer.reserve(n);
    };
    reserve(split->mainPlan.commands, mainCount);
    std::vector<bool> reused(count);
    for (size_t i = 0; i < count; ++i) {
        auto& host = split->containers[i];
        if (previous && i < previous->containers.size() && previous->mainPlan.sourceRenderSnapshot &&
            metadata.sourceRenderSnapshot->reusedHost(i, *previous->mainPlan.sourceRenderSnapshot)) {
            const auto& old = previous->containers[i];
            if (host.spec.identifier == old.spec.identifier && host.spec.kind == old.spec.kind &&
                host.spec.frame.x == old.spec.frame.x && host.spec.frame.y == old.spec.frame.y &&
                host.spec.pinnedLeadingWidth == old.spec.pinnedLeadingWidth &&
                sizes[i].scrolling == old.renderPlan.commands.size() && sizes[i].pinned == old.pinnedPlan.commands.size()) {
                host.renderPlan.commands.shareFrozen(old.renderPlan.commands);
                host.pinnedPlan.commands.shareFrozen(old.pinnedPlan.commands);
                host.renderPlan.reuseFrozenPaint(old.renderPlan);
                host.pinnedPlan.reuseFrozenPaint(old.pinnedPlan);
                host.renderPlan.directCommandCount = old.renderPlan.directCommandCount;
                host.pinnedPlan.directCommandCount = old.pinnedPlan.directCommandCount;
                reused[i] = true;
                continue;
            }
        }
        reserve(host.renderPlan.commands, sizes[i].scrolling);
        split->containers[i].pinnedPlan.commands.reserve(sizes[i].pinned);
    }
    for (size_t i = 0; i < items.size(); ++i) {
        if (routes[i] != count && reused[routes[i]]) continue;
        auto* host = routes[i] == count ? nullptr : &split->containers[routes[i]];
        auto& plan = host ? host->renderPlan : split->mainPlan;
        auto& buffer = plan.commands;
        constexpr size_t page = RenderCommandBuffer::pageSize;
        const bool pinned = host && host->spec.pinnedLeadingWidth > 0;
        // A full page has an empty tail. Avoid re-indexing every command
        // in an already contiguous frozen page on the hot append path.
        if (previous && buffer.pages_ && !buffer.pages_->tail && items.size() - i >= page &&
            !(pinned && items[i].semantic == RenderSemantic::CodeLineNumber)) {
            const RenderPlan* old = host ? nullptr : &previous->mainPlan;
            if (host && routes[i] < previous->containers.size()) {
                const auto& prior = previous->containers[routes[i]];
                if (prior.spec.kind == host->spec.kind && prior.spec.identifier == host->spec.identifier &&
                    prior.spec.frame.x == host->spec.frame.x && prior.spec.frame.y == host->spec.frame.y &&
                    prior.spec.pinnedLeadingWidth == host->spec.pinnedLeadingWidth)
                    old = &prior.renderPlan;
            }
            // Exact fragment identity also verifies the source, style and glyph
            // placement. Reuse only complete pages with identical paint order.
            const size_t slot = buffer.pages_->full.size();
            if (old && old->sourceRenderSnapshot && old->commands.pages_ && slot < old->commands.pages_->full.size()) {
                const auto& commands = *old->commands.pages_->full[slot];
                const auto& before = old->sourceRenderSnapshot->fragments();
                size_t matched = 0, direct = 0;
                for (; matched < page; ++matched) {
                    const auto& cmd = commands[matched];
                    const size_t index = i + matched;
                    if (routes[index] != routes[i] || index >= before.size() || &items[index] != &before[index] ||
                        cmd.fragmentId != items[index].id ||
                        (pinned && (items[index].semantic == RenderSemantic::CodeLineNumber || items[index].type == FrameTypeCode))) break;
                    if (cmd.canRenderDirectly()) ++direct;
                }
                if (matched == page && buffer.sharePage(old->commands, slot * page)) {
                    plan.directCommandCount += direct;
                    i += page - 1;
                    continue;
                }
            }
        }
        auto command = host ? RenderCommandFactory::commandForHost(items[i]) : RenderCommandFactory::commandFor(items[i]);
        if (!command.validForPublication()) return {};
        if (host && !prepareLocal(*host, command)) continue;
        if (command.canRenderDirectly()) ++plan.directCommandCount;
        buffer.appendPublished(std::move(command));
    }
    // The general path keeps non-mountable hosts in the main plan.
    for (const auto& host : split->containers) if (!host.renderPlan.directCommandCount) return {};
    return split;
}

RenderPlan BlockContainerPlanner::playbackLayer(const RenderPlan& plan, BlockPaintLayer layer) {
    // Public callers may retain mutable references into their input plan.
    return playbackLayerImpl(plan, layer, false);
}

RenderPlan BlockContainerPlanner::playbackLayerImpl(const RenderPlan& plan, BlockPaintLayer layer, bool frozen) {
    RenderPlan result = emptyPlanLike(plan);
    const auto include = [layer](const FrameRenderCommand& command) {
        // Inline decorations belong to the foreground, so hidden cell text does
        // not leave underlines/highlight backgrounds visible in advance.
        const bool background = command.type == FrameRenderCommandType::DrawTable ||
            command.type == FrameRenderCommandType::DrawTableCell ||
            command.frameType == FrameTypeCode;
        return layer == BlockPaintLayer::Complete || background == (layer == BlockPaintLayer::Background);
    };
    size_t count = 0;
    for (size_t i = 0; i < plan.commands.size(); ++i) {
        const auto& command = plan.commands.publishedAt(i);
        if (!include(command)) continue;
        if (!frozen) appendCommand(result, command);
        else {
            ++count;
            if (command.canRenderDirectly()) ++result.directCommandCount;
        }
    }
    if (frozen) result.commands.selectFrozen(plan.commands, count, include);
    return result;
}

BlockContainerRenderPlanSplit BlockContainerPlanner::split(const RenderPlan& plan) {
    BlockContainerRenderPlanSplit split;
    split.mainPlan = emptyPlanLike(plan);
    std::unordered_map<std::string, std::vector<const FrameRenderCommand*>> commandsByHost;
    for (size_t i = 0; i < plan.commands.size(); ++i) {
        const auto& command = plan.commands.publishedAt(i);
        if (!command.blockContainerId.empty()) commandsByHost[command.blockContainerId].push_back(&command);
    }
    std::unordered_set<std::string> mountedHostIds;
    size_t hostedCommandCount = 0;
    for (const BlockContainerPlacement& placement : plan.blockContainerPlacements) {
        if (placement.kind == BlockContainerKind::None || placement.identifier.empty()) continue;
        BlockContainerRenderPlan host;
        host.spec = makeMountSpec(placement);
        if (!host.spec.ready()) continue;
        host.renderPlan = emptyPlanLike(plan);
        host.pinnedPlan = emptyPlanLike(plan);
        host.pinnedPlan.layoutWidth = host.spec.pinnedLeadingWidth;
        host.renderPlan.layoutWidth = host.spec.viewport.contentRect.width;
        const auto commands = commandsByHost.find(host.spec.identifier);
        if (commands == commandsByHost.end()) continue;
        size_t scrollingCount = commands->second.size();
        size_t pinnedCount = 0;
        if (host.spec.pinnedLeadingWidth > 0) {
            for (const auto* command : commands->second) {
                if (command->payload.semantic == RenderSemantic::CodeLineNumber) {
                    --scrollingCount;
                    ++pinnedCount;
                } else if (command->frameType == FrameTypeCode && command->payload.semantic == RenderSemantic::CodeBlock) {
                    ++pinnedCount;
                }
            }
        }
        host.renderPlan.commands.reserve(scrollingCount);
        host.pinnedPlan.commands.reserve(pinnedCount);
        for (const FrameRenderCommand* command : commands->second) {
            FrameRenderCommand local;
            local.type = command->type;
            local.frameType = command->frameType;
            local.fragmentId = command->fragmentId;
            local.payload = command->payload;
            if (prepareLocal(host, local)) appendCommand(host.renderPlan, std::move(local));
        }
        if (host.renderPlan.directCommandCount == 0) continue;
        if (mountedHostIds.insert(host.spec.identifier).second) hostedCommandCount += commands->second.size();
        split.containers.push_back(std::move(host));
    }
    split.mainPlan.commands.reserve(plan.commands.size() - hostedCommandCount);
    for (size_t i = 0; i < plan.commands.size(); ++i) {
        const auto& command = plan.commands.publishedAt(i);
        if (!command.blockContainerId.empty() && mountedHostIds.count(command.blockContainerId) != 0) continue;
        appendCommand(split.mainPlan, command);
    }
    return split;
}

}
