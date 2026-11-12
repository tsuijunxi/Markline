//
//  AccessibilitySnapshot.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AccessibilitySnapshot.h"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#include "RenderNode.h"
#include "UnicodeUtil.h"

namespace md {

bool AccessibilityNode::supportsAction(AccessibilityAction action) const {
    return std::find(actions.begin(), actions.end(), action) != actions.end();
}

void applyAccessibilityDocumentIdentities(AccessibilitySnapshot& snapshot, const std::vector<AccessibilityDocumentIdentity>& identities,
    uint64_t activeGeneration) {
    for (const auto& identity : identities) {
        if (identity.generation != activeGeneration || identity.nodeId < 0 || identity.hostId == 0 || identity.stableId.empty()) continue;
        auto node = std::find_if(snapshot.nodes.begin(), snapshot.nodes.end(),
            [&](const AccessibilityNode& candidate) { return candidate.id == identity.nodeId; });
        if (node == snapshot.nodes.end()) continue;
        node->hostId = identity.hostId;
        node->stableId = identity.stableId;
    }
}

AccessibilityRole accessibilityRoleForItem(const FrameRenderItem& item) {
    switch (item.role) {
        case HitRegionRoleLink:
            return AccessibilityRole::Link;
        case HitRegionRoleImage:
            return AccessibilityRole::Image;
        case HitRegionRoleTask:
            return AccessibilityRole::Task;
        case HitRegionRoleNone:
            break;
    }

    switch (item.type) {
        case FrameTypeParagraph:
            return AccessibilityRole::Paragraph;
        case FrameTypeLine:
            return AccessibilityRole::Line;
        case FrameTypeText:
        case FrameTypeInline:
            return AccessibilityRole::Text;
        case FrameTypeCode:
            return AccessibilityRole::Code;
        case FrameTypeList:
            return AccessibilityRole::List;
        case FrameTypeQuote:
            return AccessibilityRole::Quote;
        case FrameTypeTable:
            return AccessibilityRole::Table;
        case FrameTypeTableCell:
            return AccessibilityRole::TableCell;
        case FrameTypeRule:
            return AccessibilityRole::Rule;
        case FrameTypeCustomView:
            return AccessibilityRole::CustomView;
        case FrameTypeHorizontal:
        case FrameTypeVertical:
        case FrameTypeScale:
            return AccessibilityRole::Container;
        case FrameTypeGlue:
        case FrameTypeStrut:
        case FrameTypeUnknown:
            return AccessibilityRole::Unknown;
    }
    return AccessibilityRole::Unknown;
}


static std::vector<AccessibilityAction> actionsForNode(const AccessibilityNode& node) {
    switch (node.role) {
        case AccessibilityRole::Link:
            return {AccessibilityAction::Activate, AccessibilityAction::Open};
        case AccessibilityRole::Image:
            return {AccessibilityAction::Open, AccessibilityAction::Inspect};
        case AccessibilityRole::Task:
            return {AccessibilityAction::Toggle};
        case AccessibilityRole::Code:
        case AccessibilityRole::Text:
        case AccessibilityRole::Paragraph:
        case AccessibilityRole::Heading:
            return {AccessibilityAction::Copy};
        case AccessibilityRole::Table:
        case AccessibilityRole::TableCell:
            return {AccessibilityAction::Inspect};
        case AccessibilityRole::CustomView:
            if (node.interactive) return {AccessibilityAction::Activate};
            return {};
        default:
            return {};
    }
}

static AccessibilityNode makeAccessibilityNode(const FrameRenderItem& item) {
    AccessibilityNode node;
    node.id = item.id;
    node.targetIdentifier = item.interactionTargetId;
    node.parentId = item.parentId;
    node.role = accessibilityRoleForItem(item);
    node.blockContainerId = item.blockContainerId;
    node.rect = item.rect;
    node.sourceRange = item.sourceRange;
    node.lineIndex = item.lineIndex;
    node.paintOrder = item.paintOrder;
    node.interactive = item.role != HitRegionRoleNone;
    node.url = item.url;
    node.label = item.accessibilityLabel.empty() ? item.text : item.accessibilityLabel;
    if (!item.imageResourceId.empty()) node.imageResourceIds.push_back(item.imageResourceId);
    else if (item.role == HitRegionRoleImage && !item.url.empty()) node.imageResourceIds.push_back(item.url);
    node.checked = item.taskMark == "x" || item.taskMark == "X";
    node.actions = actionsForNode(node);
    return node;
}

static FrameRect unionRect(const FrameRect& left, const FrameRect& right) {
    const double minX = std::min(left.x, right.x);
    const double minY = std::min(left.y, right.y);
    const double maxX = std::max(left.x + left.width, right.x + right.width);
    const double maxY = std::max(left.y + left.height, right.y + right.height);
    return {minX, minY, maxX - minX, maxY - minY};
}

static void mergeReadingNode(AccessibilityNode& target, const AccessibilityNode& fragment) {
    for (const auto& resource : fragment.imageResourceIds) {
        if (std::find(target.imageResourceIds.begin(), target.imageResourceIds.end(), resource) == target.imageResourceIds.end()) {
            target.imageResourceIds.push_back(resource);
        }
    }
    target.rect = unionRect(target.rect, fragment.rect);
    if (target.sourceRange.isValid() && fragment.sourceRange.isValid()) {
        target.sourceRange.start = std::min(target.sourceRange.start, fragment.sourceRange.start);
        target.sourceRange.end = std::max(target.sourceRange.end, fragment.sourceRange.end);
    } else if (fragment.sourceRange.isValid()) {
        target.sourceRange = fragment.sourceRange;
    }
    target.paintOrder = std::min(target.paintOrder, fragment.paintOrder);
    if (!fragment.label.empty()) target.label += fragment.label;
}

static void collectRenderNodes(const RenderNode& node, std::unordered_map<int, const RenderNode*>& nodes) {
    nodes[node.nodeId()] = &node;
    for (const auto* child : node.children()) if (child) collectRenderNodes(*child, nodes);
}

static std::string whitespaceBetween(const std::string& source, SourceRange previous, SourceRange next) {
    if (!previous.isValid() || !next.isValid() || next.start <= previous.end || static_cast<size_t>(next.start) > source.size()) return {};
    const auto gap = source.substr(previous.end, next.start - previous.end);
    std::string result;
    for (const auto& point : decodeUtf8(gap)) {
        const auto category = unicodeCategory(point.value);
        if ((point.value >= 9 && point.value <= 13) || point.value == 0x85 || (!category.empty() && category.front() == 'Z')) result.append(gap, point.offset, point.length);
    }
    return result;
}

const AccessibilityNode* AccessibilitySnapshot::nodeById(int id) const {
    auto it = std::find_if(nodes.begin(), nodes.end(), [id](const AccessibilityNode& node) {
        return node.id == id;
    });
    return it == nodes.end() ? nullptr : &(*it);
}

AccessibilitySnapshot buildAccessibilitySnapshot(const RenderTree& frameTree) {
    return buildAccessibilitySnapshot(frameTree, 0);
}

AccessibilitySnapshot buildAccessibilitySnapshot(const RenderTree& frameTree, uint64_t revision) {
    return buildAccessibilitySnapshot(frameTree, revision, {});
}

AccessibilitySnapshot buildAccessibilitySnapshot(const RenderTree& frameTree, uint64_t revision, const std::string& source) {
    AccessibilitySnapshot snapshot;
    snapshot.usesRenderTree = frameTree.layoutRoot() != nullptr;
    snapshot.revision = revision;
    std::unordered_map<int, const RenderNode*> renderNodes;
    if (frameTree.layoutRoot()) collectRenderNodes(*frameTree.layoutRoot(), renderNodes);
    std::unordered_map<std::string, const BlockContainerPlacement*> codeBlocks;
    for (const auto& placement : frameTree.renderSnapshot()->blockContainerPlacements()) {
        if (placement.kind == BlockContainerKind::CodeBlock) codeBlocks.emplace(placement.identifier, &placement);
    }
    std::vector<const FrameRenderItem*> readingItems;
    std::unordered_map<int, const FrameRenderItem*> fragments;
    for (const auto& item : frameTree.queryIndex()) fragments[item.id] = &item;
    std::unordered_set<int> payloadParents;
    for (const auto& item : frameTree.queryIndex()) {
        if (item.text.empty() && item.accessibilityLabel.empty()) continue;
        for (int parent = item.parentId; parent >= 0;) {
            payloadParents.insert(parent);
            const auto found = fragments.find(parent);
            parent = found == fragments.end() ? -1 : found->second->parentId;
        }
    }
    for (const auto& item : frameTree.queryIndex()) {
        if (item.semantic == RenderSemantic::ListMarker || item.semantic == RenderSemantic::CodeLineNumber || item.semantic == RenderSemantic::InlineCodeBackground || item.semantic == RenderSemantic::Underline || item.semantic == RenderSemantic::Strikethrough) continue;
        const bool code = codeBlocks.count(item.blockContainerId) > 0;
        if (code && item.type != FrameTypeCode) continue;
        if (!code && item.role == HitRegionRoleNone && payloadParents.count(item.id)) {
            auto container = makeAccessibilityNode(item);
            container.label.clear();
            snapshot.nodes.push_back(std::move(container));
            continue;
        }
        if (code || !item.text.empty() || !item.accessibilityLabel.empty() || item.role != HitRegionRoleNone) readingItems.push_back(&item);
        else snapshot.nodes.push_back(makeAccessibilityNode(item));
    }
    std::stable_sort(readingItems.begin(), readingItems.end(), [](const FrameRenderItem* left, const FrameRenderItem* right) {
        if (left->sourceRange.start != right->sourceRange.start) return left->sourceRange.start < right->sourceRange.start;
        if (left->sourceRange.end != right->sourceRange.end) return left->sourceRange.end < right->sourceRange.end;
        if (left->decodedTextOffset != right->decodedTextOffset) return left->decodedTextOffset < right->decodedTextOffset;
        return left->paintOrder < right->paintOrder;
    });
    std::unordered_map<int, size_t> interactiveTargets;
    std::vector<SourceRange> lastLabelRanges(snapshot.nodes.size());
    int previousOwner = -1;
    size_t previousGroup = 0;
    bool previousText = false;
    for (const FrameRenderItem* fragment : readingItems) {
        const auto& item = *fragment;
        AccessibilityNode node = makeAccessibilityNode(item);
        const auto owner = renderNodes.find(item.nodeId);
        if (owner != renderNodes.end()) {
            node.headingLevel = owner->second->headingLevel();
            if (!node.interactive && (node.role == AccessibilityRole::Text || node.role == AccessibilityRole::Paragraph)) {
                if (node.headingLevel > 0) node.role = AccessibilityRole::Heading;
                else if (owner->second->kind() == RenderNodeKind::Paragraph) node.role = AccessibilityRole::Paragraph;
            }
        }
        const auto code = codeBlocks.find(item.blockContainerId);
        if (code != codeBlocks.end()) { node.label = code->second->codeText; node.role = AccessibilityRole::Code; }
        node.actions = actionsForNode(node);
        const bool text = !node.interactive && (node.role == AccessibilityRole::Text || node.role == AccessibilityRole::Paragraph || node.role == AccessibilityRole::Heading);
        if (text && previousText && previousOwner == item.nodeId && item.nodeId >= 0) {
            auto& group = snapshot.nodes[previousGroup];
            const auto gap = whitespaceBetween(source, lastLabelRanges[previousGroup], node.sourceRange);
            group.label += gap;
            if (!node.label.empty()) lastLabelRanges[previousGroup] = node.sourceRange;
            mergeReadingNode(group, node);
            continue;
        }
        previousText = text;
        previousOwner = item.nodeId;
        previousGroup = snapshot.nodes.size();
        if (node.interactive && node.targetIdentifier >= 0) {
            const auto inserted = interactiveTargets.emplace(node.targetIdentifier, snapshot.nodes.size());
            if (!inserted.second) {
                auto& group = snapshot.nodes[inserted.first->second];
                group.label += whitespaceBetween(source, lastLabelRanges[inserted.first->second], node.sourceRange);
                if (!node.label.empty()) lastLabelRanges[inserted.first->second] = node.sourceRange;
                mergeReadingNode(group, node);
                continue;
            }
        }
        lastLabelRanges.push_back(node.label.empty() ? SourceRange() : node.sourceRange);
        snapshot.nodes.push_back(std::move(node));
    }
    const std::shared_ptr<const RenderSnapshot>& layout = frameTree.renderSnapshot();
    if (layout) {
        for (const auto& target : interactiveTargets) {
            EventTarget eventTarget;
            EventPath path;
            if (!layout->targetForIdentifier(target.first, eventTarget, path)) continue;
            AccessibilityNode& node = snapshot.nodes[target.second];
            if (node.label.empty()) node.label = eventTarget.label();
            node.url = eventTarget.url();
            if (eventTarget.sourceRange().isValid()) node.sourceRange = eventTarget.sourceRange();
            if (eventTarget.role() == HitRegionRoleTask) {
                node.checked = eventTarget.taskMark() == "x" || eventTarget.taskMark() == "X";
                if (node.label.empty()) node.label = "Task";
            }
        }
    }
    std::unordered_map<int, size_t> indices;
    for (size_t index = 0; index < snapshot.nodes.size(); ++index) indices[snapshot.nodes[index].id] = index;
    for (AccessibilityNode& node : snapshot.nodes) {
        if (node.parentId < 0) continue;
        const auto parent = indices.find(node.parentId);
        if (parent != indices.end() && node.parentId != node.id) snapshot.nodes[parent->second].children.push_back(node.id);
    }
    std::stable_sort(snapshot.nodes.begin(), snapshot.nodes.end(), [](const AccessibilityNode& left, const AccessibilityNode& right) {
        if (left.sourceRange.start != right.sourceRange.start) return left.sourceRange.start < right.sourceRange.start;
        return left.paintOrder < right.paintOrder;
    });
    for (auto& node : snapshot.nodes) node.snapshotRevision = revision;
    return snapshot;
}

}
