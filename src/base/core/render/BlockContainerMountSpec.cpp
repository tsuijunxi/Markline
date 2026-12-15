//
//  BlockContainerMountSpec.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "BlockContainerMountSpec.h"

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

}


RenderPlan BlockContainerPlanner::playbackLayer(const RenderPlan& plan, BlockPaintLayer layer) {
    RenderPlan result = emptyPlanLike(plan);
    for (const auto& command : plan.commands) {
        // Inline decorations belong to the foreground, so hidden cell text does
        // not leave underlines/highlight backgrounds visible in advance.
        const bool background = command.type == FrameRenderCommandType::DrawTable ||
            command.type == FrameRenderCommandType::DrawTableCell ||
            command.frameType == FrameTypeCode;
        if (layer == BlockPaintLayer::Complete || background == (layer == BlockPaintLayer::Background))
            appendCommand(result, command);
    }
    return result;
}

BlockContainerRenderPlanSplit BlockContainerPlanner::split(const RenderPlan& plan) {
    BlockContainerRenderPlanSplit split;
    split.mainPlan = emptyPlanLike(plan);
    std::unordered_map<std::string, std::vector<const FrameRenderCommand*>> commandsByHost;
    for (const auto& command : plan.commands) {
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
            translateCommandToHost(local, host.spec.frame);
            if (host.spec.pinnedLeadingWidth > 0) {
                if (local.payload.semantic == RenderSemantic::CodeLineNumber) {
                    appendCommand(host.pinnedPlan, std::move(local));
                    continue;
                }
                else if (local.frameType == FrameTypeCode && local.payload.semantic == RenderSemantic::CodeBlock) {
                    FrameRenderCommand background = local;
                    background.payload.rect.width = host.spec.pinnedLeadingWidth;
                    background.payload.visibleRect = background.payload.rect;
                    appendCommand(host.pinnedPlan, std::move(background));
                }
            }
            appendCommand(host.renderPlan, std::move(local));
        }
        if (host.renderPlan.directCommandCount == 0) continue;
        if (mountedHostIds.insert(host.spec.identifier).second) hostedCommandCount += commands->second.size();
        split.containers.push_back(std::move(host));
    }
    split.mainPlan.commands.reserve(plan.commands.size() - hostedCommandCount);
    for (const FrameRenderCommand& command : plan.commands) {
        if (!command.blockContainerId.empty() && mountedHostIds.count(command.blockContainerId) != 0) continue;
        appendCommand(split.mainPlan, command);
    }
    return split;
}

}
