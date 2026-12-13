//
//  ListItemSpecNode.cpp
//  Markline
//
//  Created by tsuijunxi on 27/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ListItemSpecNode.h"
#include "InlineRenderNode.h"
#include "LeafRenderNode.h"
#include "ListItemRenderNode.h"
#include "ListRenderNode.h"
#include "ParagraphRenderNode.h"
#include "SpecNodeGroup.h"

namespace md {

bool ListItemSpecNode::isBlockKind(RenderNodeKind kind) {
    return kind == RenderNodeKind::Paragraph || kind == RenderNodeKind::Quote || kind == RenderNodeKind::List || kind == RenderNodeKind::Table ||
           kind == RenderNodeKind::CodeBlock || kind == RenderNodeKind::Rule;
}

ListItemSpecNode::ListItemSpecNode(const std::shared_ptr<SpecNode>& base, int orderIndex, std::string orderDelimiter, bool isTask, const std::string& mark, const SourceRange& taskMarkRange, const std::string& interactionOwnerId, const std::vector<std::shared_ptr<SpecNode>>& subs, std::vector<InlineItem> directInlineItems)
    : orderIndex(orderIndex),
      orderDelimiter(std::move(orderDelimiter)),
      isTask(isTask),
      mark(mark),
      taskMarkRange(taskMarkRange),
      interactionOwnerId(interactionOwnerId),
      base(base),
      subs(subs),
      directInlineItems(std::move(directInlineItems)) {
}



std::unique_ptr<RenderNode> ListItemSpecNode::buildRenderNode(const RenderNodeMetadata& overrides) const {
    auto metadata = renderMetadata(overrides);
    if (isTask && !overrides.interaction.active()) {
        metadata.interaction = InteractionSpec(HitRegionRoleTask, {}, taskMarkRange.isValid() ? taskMarkRange : sourceRange, interactionOwnerId, mark);
    }
    auto item = std::make_unique<ListItemRenderNode>(metadata);

    std::string marker;
    if (isTask) {
        marker = mark == "x" || mark == "X" ? u8"\u2611\uFE0E " : u8"\u2610\uFE0E ";
    } else if (orderIndex >= 0) {
        marker = std::to_string(orderIndex) + orderDelimiter + " ";
    } else {
        marker = u8"● ";
    }
    std::unique_ptr<LeafRenderNode> markerFrame = std::make_unique<LeafRenderNode>(IntrinsicSize{}, RenderNodeKind::Text);
    markerFrame->setText(marker);
#if defined(DEBUG) && DEBUG
    markerFrame->setStyleToken("list.marker");
#endif
    markerFrame->setSemantic(RenderSemantic::ListMarker);
    markerFrame->setSourceRange(taskMarkRange.isValid() ? taskMarkRange : sourceRange);
    item->appendChild(std::move(markerFrame));

    if (const auto row = std::dynamic_pointer_cast<SpecNodeGroup>(base)) {
        std::unique_ptr<InlineRenderNode> inlineContent;
        ParagraphRenderNode* directParagraph = nullptr;
        size_t directParagraphCount = 0;
        const auto flushInlineContent = [&]() {
            if (inlineContent && !inlineContent->children().empty()) {
                auto paragraph = std::make_unique<ParagraphRenderNode>(false);
                paragraph->setSourceRange(sourceRange);
                paragraph->setStableNodeId(stableNodeId);
                paragraph->appendChild(std::move(inlineContent));
                directParagraph = paragraph.get();
                ++directParagraphCount;
                item->appendChild(std::move(paragraph));
            }
        };
        for (const auto& element : row->getElements()) {
            if (!element) continue;
            std::unique_ptr<RenderNode> content = element->buildRenderNode();
            if (!content) continue;
            if (isBlockKind(content->kind())) {
                flushInlineContent();
                item->appendChild(std::move(content));
                continue;
            }
            if (!inlineContent) inlineContent = std::make_unique<InlineRenderNode>();
            if (content->semantic() == RenderSemantic::LineBreak && inlineContent->children().empty()) {
                continue;
            }
            inlineContent->appendChild(std::move(content));
        }
        flushInlineContent();
        if (directParagraphCount == 1 && directParagraph) {
            directParagraph->setInlineItems(directInlineItems);
        }
    } else if (base) {
        std::unique_ptr<RenderNode> content = base->buildRenderNode();
        if (content) item->appendChild(std::move(content));
    }

    if (!subs.empty()) {
        std::unique_ptr<ListRenderNode> nested = std::make_unique<ListRenderNode>();
        for (const auto& element : subs) {
            if (!element) continue;
            std::unique_ptr<RenderNode> child = element->buildRenderNode();
            if (child) nested->appendChild(std::move(child));
        }
        if (!nested->children().empty()) item->appendChild(std::move(nested));
    }
    return item;
}

} // namespace md
