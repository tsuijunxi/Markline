//
//  InlineContent.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "InlineContent.h"
#include "SyntaxNode.h"

#include <iterator>
#include <utility>

namespace md {
namespace {

struct InlineSemanticContext {
    InlineStyle style;
    HitRegionRole role = HitRegionRoleNone;
    std::string url;
    std::string interactionOwnerId;
    std::string taskMark;
    std::map<std::string, std::string> metadata;
};

void applyNodeSemantics(SyntaxNode& node, InlineSemanticContext& context) {
    // Table dimensions belong to the table syntax node. Inheriting them
    // would change every cell's shaping request whenever a row is appended.
    if (node.getName() == "table") {
        for (const auto& entry : node.mAttributes) {
            if (entry.first != "col_count" && entry.first != "head_row_count" && entry.first != "body_row_count")
                context.metadata.insert(entry);
        }
    } else {
        context.metadata.insert(node.mAttributes.begin(), node.mAttributes.end());
    }
    if (node.getNodeCode() == NodeCode::Text) return;
    if (node.getName() == "sub") context.style.scriptPosition = InlineScriptPosition::Subscript;
    if (node.getName() == "sup") context.style.scriptPosition = InlineScriptPosition::Superscript;
    switch (node.getNodeCode()) {
        case NodeCode::Bold: context.style.bold = true; break;
        case NodeCode::Italic: context.style.italic = true; break;
        case NodeCode::Code: context.style.code = true; break;
        case NodeCode::Strikethrough: context.style.strikethrough = true; break;
        case NodeCode::Underline: context.style.underline = true; break;
        case NodeCode::Link: {
            const auto href = node.mAttributes.find("href");
            if (href != node.mAttributes.end() && !href->second.empty()) {
                context.role = HitRegionRoleLink;
                context.url = href->second;
                context.interactionOwnerId = node.stableNodeId();
            } else {
                context.role = HitRegionRoleNone;
                context.url.clear();
                context.interactionOwnerId.clear();
            }
            break;
        }
        default: break;
    }
    if (node.getName() == "li") {
        const auto task = node.mAttributes.find("is_task");
        if (task != node.mAttributes.end() && task->second == "1") {
            context.role = HitRegionRoleTask;
            context.interactionOwnerId = node.stableNodeId();
            context.metadata["eventAction"] = "toggle-task";
            const auto mark = node.mAttributes.find("mark");
            if (mark != node.mAttributes.end()) context.taskMark = mark->second;
        }
    }
}

InlineSemanticContext inheritedSemantics(SyntaxNode& node) {
    std::vector<std::shared_ptr<SyntaxNode>> ancestors;
    std::weak_ptr<SyntaxNode> parent = node.getParent();
    while (const std::shared_ptr<SyntaxNode> current = parent.lock()) {
        ancestors.push_back(current);
        parent = current->getParent();
    }
    InlineSemanticContext context;
    for (auto iterator = ancestors.rbegin(); iterator != ancestors.rend(); ++iterator) {
        applyNodeSemantics(**iterator, context);
    }
    return context;
}

void applyItemSemantics(InlineItem& item, const InlineSemanticContext& context, const std::string& stableNodeId) {
    item.style = context.style;
    item.role = context.role;
    item.url = context.url;
    item.stableNodeId = stableNodeId;
    item.interactionOwnerId = context.interactionOwnerId;
    item.taskMark = context.taskMark;
    item.metadata = context.metadata;
}

std::vector<InlineItem> collectInlineItems(SyntaxNode& node, InlineSemanticContext context) {
    applyNodeSemantics(node, context);
    if (node.getNodeCode() == NodeCode::Text) {
        const SourceRange range = node.getSourceRange();
        std::vector<InlineItem> items = InlineItemBuilder::fromText(node.getName(), range.isValid() ? range.start : 0);
        for (InlineItem& item : items) {
            // Decoded entities (including equal-byte-length replacements) are
            // indivisible source tokens. Synthetic text may have an empty range.
            if (range.isValid() && (node.textSourceIsAtomic() ||
                range.end - range.start != static_cast<int>(node.getName().size()))) {
                item.sourceRange = range;
                item.textSourceRanges.assign(item.text.size(), range);
            }
            applyItemSemantics(item, context, node.stableNodeId());
        }
        return items;
    }
    if (node.getName() == "br") {
        const auto kind = node.mAttributes.find("break-kind");
        const bool hard = kind == node.mAttributes.end() || kind->second == "hard";
        return {hard ? InlineItem::hardBreak(node.getSourceRange()) : InlineItem::softBreak(node.getSourceRange())};
    }
    if (node.getName() == "img") {
        InlineItem item;
        item.type = InlineItemType::InlineImage;
        item.sourceRange = node.getSourceRange();
        item.stableNodeId = node.stableNodeId();
        item.interactionOwnerId = node.stableNodeId();
        item.metadata = context.metadata;
        const auto source = node.mAttributes.find("src");
        const bool hasSource = source != node.mAttributes.end() && !source->second.empty();
        if (hasSource) {
            const bool linked = context.role == HitRegionRoleLink && !context.url.empty();
            item.role = linked ? HitRegionRoleLink : HitRegionRoleImage;
            item.url = linked ? context.url : source->second;
            if (linked) item.interactionOwnerId = context.interactionOwnerId;
            item.metadata["fallback"] = "image-resource";
        } else {
            item.metadata["fallback"] = "blocked-image-resource";
        }
        std::string alt;
        for (const auto& child : node.mChildren) if (child) alt += child->getRawContent();
        const auto altAttribute = node.mAttributes.find("alt");
        if (altAttribute != node.mAttributes.end() && !altAttribute->second.empty()) alt = altAttribute->second;
        item.metadata["alt"] = alt;
        if (!hasSource) {
            if (alt.empty()) return {};
            item.type = InlineItemType::TextRun;
            item.text = alt;
            item.textSourceRanges.assign(alt.size(), item.sourceRange);
            applyItemSemantics(item, context, node.stableNodeId());
            item.metadata["fallback"] = "blocked-image-resource";
            item.metadata["alt"] = alt;
        }
        return {std::move(item)};
    }
    InlineItem attachment;
    if (node.isCustomInline()) {
        attachment.type = InlineItemType::InlineCustomView;
        attachment.sourceRange = node.getSourceRange();
        attachment.stableNodeId = node.stableNodeId();
        applyItemSemantics(attachment, context, node.stableNodeId());
        attachment.metadata.insert(node.mAttributes.begin(), node.mAttributes.end());
        return {std::move(attachment)};
    }
    if (node.getNodeType() == SyntaxNodeType::SyntaxNodeTypeInline && node.mChildren.empty()) {
        InlineItem item = InlineItem::textRun("[unsupported:" + node.getName() + "]", node.getSourceRange());
        applyItemSemantics(item, context, node.stableNodeId());
        item.metadata["fallback"] = "unknown-node";
        item.metadata["unknown-node-name"] = node.getName();
        return {std::move(item)};
    }

    std::vector<InlineItem> items;
    for (const auto& child : node.mChildren) {
        if (!child) continue;
        std::vector<InlineItem> childItems = collectInlineItems(*child, context);
        items.insert(items.end(), std::make_move_iterator(childItems.begin()), std::make_move_iterator(childItems.end()));
    }
    return items;
}

}

std::vector<InlineItem> buildInlineItems(SyntaxNode& node) {
    return collectInlineItems(node, inheritedSemantics(node));
}

std::vector<InlineItem> buildDirectInlineItems(SyntaxNode& node) {
    InlineSemanticContext context = inheritedSemantics(node);
    applyNodeSemantics(node, context);
    std::vector<InlineItem> items;
    for (const auto& child : node.mChildren) {
        if (!child || (child->getNodeType() == SyntaxNodeType::SyntaxNodeTypeBlock && child->getName() != "br")) continue;
        std::vector<InlineItem> childItems = collectInlineItems(*child, context);
        items.insert(items.end(), std::make_move_iterator(childItems.begin()), std::make_move_iterator(childItems.end()));
    }
    return items;
}

} // namespace md

