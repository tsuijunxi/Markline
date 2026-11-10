//
//  TableSyntaxNode.cpp
//  Markline
//
//  Created by tsuijunxi on 20/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "TableSyntaxNode.h"
#include "InlineContent.h"
#include "TheadSyntaxNode.h"
#include "ThSyntaxNode.h"
#include "TbodySyntaxNode.h"
#include "ParagraphSpecNode.h"
#include "TableSpecNode.h"

namespace md {
namespace {

std::shared_ptr<SpecNode> paragraphCell(const std::shared_ptr<SyntaxNode>& node, bool header) {
    if (!node) return {};
    const auto content = node->buildSpecNode();
    // md4c pads an incomplete streaming row with empty structural cells.
    // They are valid table content, not unsupported inline leaf nodes.
    std::vector<InlineItem> items = node->mChildren.empty() ? std::vector<InlineItem>() : buildInlineItems(*node);
    if (header) {
        for (InlineItem& item : items) item.style.bold = true;
    }
    std::shared_ptr<ParagraphSpecNode> paragraph = std::make_shared<ParagraphSpecNode>(content, false, std::move(items));
    paragraph->sourceRange = node->getSourceRange();
    paragraph->stableNodeId = node->stableNodeId();
    return paragraph;
}

}

std::shared_ptr<SpecNode> TableSyntaxNode::buildSpecNode() {
    std::vector<std::shared_ptr<SpecNode>> headCells;
    std::vector<std::vector<std::shared_ptr<SpecNode>>> bodyCells;
    std::vector<Align> aligns;

    for (const auto& section : mChildren) {
        if (const auto thead = std::dynamic_pointer_cast<TheadSyntaxNode>(section)) {
            for (const auto& row : thead->mChildren) {
                if (!row) continue;
                for (const auto& cell : row->mChildren) {
                    const auto header = std::dynamic_pointer_cast<ThSyntaxNode>(cell);
                    if (!header) continue;
                    const std::shared_ptr<SpecNode> element = paragraphCell(header, true);
                    if (!element) continue;
                    aligns.push_back(header->align);
                    headCells.push_back(element);
                }
            }
            continue;
        }
        if (const auto body = std::dynamic_pointer_cast<TbodySyntaxNode>(section)) {
            for (const auto& row : body->mChildren) {
                if (!row) continue;
                std::vector<std::shared_ptr<SpecNode>> cells;
                for (const auto& cell : row->mChildren) {
                    const std::shared_ptr<SpecNode> element = paragraphCell(cell, false);
                    if (element) cells.push_back(element);
                }
                if (!cells.empty()) bodyCells.push_back(std::move(cells));
            }
        }
    }
    std::shared_ptr<SpecNode> element = std::make_shared<TableSpecNode>(aligns, headCells, bodyCells);
    return bindSpecNode(element);
}

} // namespace md
