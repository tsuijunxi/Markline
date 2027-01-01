//
//  TableRenderNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "TableRenderNode.h"

#include "RenderNodeLayoutSupport.h"
#include "TableCellRenderNode.h"

#include <algorithm>
#include <vector>

namespace md {

std::unique_ptr<RenderNode> TableRenderNode::clone() const {
    auto result = std::make_unique<TableRenderNode>();
    cloneInto(*result);
    return result;
}

std::unique_ptr<RenderNode> TableRenderNode::cloneForReuse() const {
    auto result = std::make_unique<TableRenderNode>();
    result->prefixWidths_ = prefixWidths_;
    result->prefixRows_ = prefixRows_;
    cloneInto(*result, true);
    return result;
}

void TableRenderNode::retainColumnWidths(const TableRenderNode& previous, size_t rows) {
    if (!previous.prefixRows_ || rows < previous.prefixRows_) return;
    prefixWidths_ = previous.prefixWidths_;
    retainedRows_ = previous.prefixRows_;
}

void TableRenderNode::layout(const LayoutContext& context) {
    const LayoutContext tableContext = resolveEnvironment(context);
    const MarkdownLayoutStyle& style = RenderNodeLayoutSupport::style(tableContext);
    const bool rightToLeft = RenderNodeLayoutSupport::resolvesRightToLeft(*this, tableContext);
    const LayoutInsets& cellInsets = style.tableCellInsets;
    const double horizontalPadding = cellInsets.left + cellInsets.right;
    const double verticalPadding = cellInsets.top + cellInsets.bottom;
    constexpr double minimumColumnWidth = 44.0;

    // A streaming edit can shrink the widest cell in the final row. Keep
    // exactly one checkpoint *before* that row, without viewport stretching.
    // On append the previous tail is measured once as it becomes stable.
    size_t rowCount = 0;
    for (const auto& section : children_) {
        if (section) rowCount += section->editChildren().size();
    }
    prefixRows_ = rowCount ? rowCount - 1 : 0;
    size_t skip = retainedRows_ <= prefixRows_ ? retainedRows_ : 0;
    retainedRows_ = 0;
    if (!skip) prefixWidths_.clear();
    size_t remaining = rowCount - skip;
    std::vector<double> columnWidths;
    for (const auto& section : children_) {
        if (!section) continue;
        const auto& rows = section->editChildren();
        const size_t first = std::min(skip, rows.size());
        skip -= first;
        for (size_t i = first; i < rows.size(); ++i) {
            const bool last = --remaining == 0;
            if (last) columnWidths = prefixWidths_;
            auto& widths = last ? columnWidths : prefixWidths_;
            const auto& row = rows[i];
            if (!row) continue;
            const auto& cells = row->editChildren();
            widths.resize(std::max(widths.size(), cells.size()), minimumColumnWidth);
            for (size_t column = 0; column < cells.size(); ++column) {
                const auto& cell = cells[column];
                if (!cell) continue;
                widths[column] = std::max(widths[column], cell->intrinsicSize().maxContentWidth + horizontalPadding);
            }
        }
    }

    double width = 0.0;
    for (double columnWidth : columnWidths) width += columnWidth;
    const double viewportWidth = tableContext.constraints.maxWidth > 0.0 ? tableContext.constraints.maxWidth : width;
    if (!columnWidths.empty() && width < viewportWidth) {
        const double extra = (viewportWidth - width) / static_cast<double>(columnWidths.size());
        for (double& columnWidth : columnWidths) columnWidth += extra;
        width = viewportWidth;
    }

    std::vector<double> columnOrigins(columnWidths.size(), 0.0);
    double columnX = rightToLeft ? width : 0.0;
    for (size_t column = 0; column < columnWidths.size(); ++column) {
        if (rightToLeft) columnX -= columnWidths[column];
        columnOrigins[column] = columnX;
        if (!rightToLeft) columnX += columnWidths[column];
    }

    double y = 0.0;
    for (const auto& section : children_) {
        if (!section) continue;
        double sectionHeight = 0.0;
        for (const auto& row : section->editChildren()) {
            if (!row) continue;
            const auto& cells = row->editChildren();
            for (const auto& cell : cells) {
                if (!cell) continue;
                cell->setBorder(style.tableBorderWidth, style.tableBorderColor);
                cell->setBackgroundColor(cell->semantic() == RenderSemantic::TableHeader ? style.tableHeaderBackgroundRGBA : style.tableBackgroundRGBA);
            }
            bool retained = !cells.empty() && cells.size() == columnWidths.size();
            for (size_t column = 0; retained && column < cells.size(); ++column) {
                const auto& cell = cells[column];
                retained = cell && cell->reusesCommittedLayout() && cell->rect().height > 0 &&
                    cell->rect().width == columnWidths[column] && cell->rect().x == columnOrigins[column];
            }
            row->setReusesCommittedLayout(retained);
            if (retained) {
                const double height = cells.front()->rect().height;
                row->setRect({0.0, sectionHeight, width, height});
                sectionHeight += height;
                continue;
            }
            double rowHeight = 0.0;
            for (size_t column = 0; column < row->editChildren().size(); ++column) {
                const auto& cell = row->editChildren()[column];
                if (!cell) continue;
                const double cellWidth = columnWidths[column];
                const double contentWidth = std::max(0.0, cellWidth - horizontalPadding);
                double contentY = cellInsets.top;
                const auto* tableCell = dynamic_cast<const TableCellRenderNode*>(cell.get());
                const Align alignment = tableCell ? tableCell->alignment() : Align::Left;
                for (const auto& content : cell->editChildren()) {
                    if (!content) continue;
                    const double measured = cell->reusesCommittedLayout() ? cell->intrinsicSize().maxContentWidth
                                                                          : content->intrinsicSize().maxContentWidth;
                    const double desiredWidth = std::min(contentWidth, std::max(0.0, measured));
                    const double layoutWidth = desiredWidth > 0.0 ? desiredWidth : contentWidth;
                    LayoutContext contentContext = tableContext;
                    contentContext.constraints = {0.0, layoutWidth, 0.0, 0.0};
                    // Text alignment is width-dependent too: RTL/centered runs
                    // must not retain positions measured for the document width.
                    if (contentContext.constraints.maxWidth != content->resolvedEnvironment().constraints.maxWidth) {
                        content->measure(contentContext);
                    }
                    content->layout(contentContext);
                    FrameRect contentRect = content->rect();
                    double contentX = cellInsets.left;
                    if (alignment == Align::Center) contentX += (contentWidth - contentRect.width) * 0.5;
                    else if (alignment == Align::Right) contentX += contentWidth - contentRect.width;
                    contentRect.x = std::max(cellInsets.left, contentX);
                    contentRect.y = contentY;
                    content->setRect(contentRect);
                    contentY += contentRect.height;
                }
                rowHeight = std::max(rowHeight, contentY + cellInsets.bottom);
            }
            rowHeight = std::max(rowHeight, verticalPadding + std::max(1.0, style.tableBorderWidth));
            for (size_t column = 0; column < row->editChildren().size(); ++column) {
                const auto& cell = row->editChildren()[column];
                if (!cell) continue;
                cell->setRect({columnOrigins[column], 0.0, columnWidths[column], rowHeight});
            }
            row->setRect({0.0, sectionHeight, width, rowHeight});
            sectionHeight += rowHeight;
        }
        section->setRect({0.0, y, width, sectionHeight});
        y += sectionHeight;
    }
    rect_.width = width;
    rect_.height = y;
    BlockContainerPlacement containerPlacement;
    containerPlacement.kind = BlockContainerKind::Table;
    containerPlacement.viewport = {0.0, 0.0, std::min(width, viewportWidth), rect_.height};
    containerPlacement.content = {0.0, 0.0, width, rect_.height};
    containerPlacement.rightToLeft = rightToLeft;
    setBlockContainerPlacement(std::move(containerPlacement));
}

} // namespace md
