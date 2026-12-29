//
//  TableSpecNode.cpp
//  Markline
//
//  Created by tsuijunxi on 22/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "TableSpecNode.h"
#include "TableCellRenderNode.h"
#include "TableRenderNode.h"
#include "TableRowRenderNode.h"
#include "TableSectionRenderNode.h"
#include "Constants.h"
#include <numeric>

namespace md {

TableSpecNode::TableSpecNode(const std::vector<Align>& aligns, const SpecNodeArray1D& headCells, const SpecNodeArray2D& bodyCells) : aligns(aligns), heads(headCells), cells(bodyCells) {
    
}


namespace {

void appendTableCell(const std::shared_ptr<md::SpecNode>& element, md::TableRowRenderNode& row, md::Align alignment, bool header) {
    if (!element) return;
    std::unique_ptr<md::TableCellRenderNode> cell = std::make_unique<md::TableCellRenderNode>(alignment);
    cell->setSourceRange(element->sourceRange);
#if defined(DEBUG) && DEBUG
    cell->setStyleToken(header ? "table.header" : "table.cell");
#endif
    cell->setSemantic(header ? RenderSemantic::TableHeader : RenderSemantic::TableCell);
    std::unique_ptr<md::RenderNode> content = element->buildRenderNode();
    // The table's source end changes on append. Anchor synthetic row and
    // cell IDs to the first content node instead of the mutable table range.
    if (row.children().empty() && content && !content->stableNodeId().empty())
        row.setStableNodeId(content->stableNodeId() + "/row");
    if (content) cell->appendChild(std::move(content));
    row.appendChild(std::move(cell));
}

void appendTableRow(const std::vector<std::shared_ptr<md::SpecNode>>& cells, const std::vector<md::Align>& alignments, md::TableSectionRenderNode& section,
                    bool header) {
    std::unique_ptr<md::TableRowRenderNode> row = std::make_unique<md::TableRowRenderNode>();
    for (size_t column = 0; column < cells.size(); ++column) {
        const md::Align alignment = column < alignments.size() ? alignments[column] : md::Align::Left;
        appendTableCell(cells[column], *row, alignment, header);
    }
    section.appendChild(std::move(row));
}

}

std::unique_ptr<RenderNode> TableSpecNode::buildRenderNode(const RenderNodeMetadata& overrides) const {
    std::unique_ptr<TableRenderNode> table = std::make_unique<TableRenderNode>(renderMetadata(overrides));
    std::unique_ptr<TableSectionRenderNode> head = std::make_unique<TableSectionRenderNode>(RenderNodeKind::TableSection);
    appendTableRow(heads, aligns, *head, true);
    table->appendChild(std::move(head));

    std::unique_ptr<TableSectionRenderNode> body = std::make_unique<TableSectionRenderNode>(RenderNodeKind::TableSection);
    for (const auto& row : cells) appendTableRow(row, aligns, *body, false);
    table->appendChild(std::move(body));
    return table;
}

} // namespace md
