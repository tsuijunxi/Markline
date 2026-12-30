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
#include "TextSyntaxNode.h"
#include "TdSyntaxNode.h"
#include "TrSyntaxNode.h"
#include "BoldSyntaxNode.h"
#include "ItalicSyntaxNode.h"
#include "DelSyntaxNode.h"
#include "ULineSyntaxNode.h"
#include "CodeSyntaxNode.h"
#include "TableCellRenderNode.h"
#include "ParagraphRenderNode.h"
#include <utility>
#include <typeinfo>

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

// Compare complete inline structure, not flattened text. Identical bytes
// can acquire a different style, source map, path or interaction on reparse.
bool sameStaticSyntax(const SyntaxNode& a, const SyntaxNode& b) {
    const auto& kind = typeid(a);
    if (kind != typeid(b) ||
        (kind != typeid(TrSyntaxNode) && kind != typeid(TdSyntaxNode) && kind != typeid(TextSyntaxNode) &&
         kind != typeid(BoldSyntaxNode) && kind != typeid(ItalicSyntaxNode) && kind != typeid(DelSyntaxNode) &&
         kind != typeid(ULineSyntaxNode) && kind != typeid(CodeSyntaxNode))) return false;
    const auto x = a.getSourceRange(), y = b.getSourceRange();
    if (!x.isValid() || x.start != y.start || x.end != y.end || a.stableNodeId() != b.stableNodeId() ||
        a.getName() != b.getName() || a.textSourceIsAtomic() != b.textSourceIsAtomic() ||
        a.mAttributes != b.mAttributes || a.mChildren.size() != b.mChildren.size()) return false;
    for (size_t i = 0; i < a.mChildren.size(); ++i) {
        const auto& child = a.mChildren[i];
        const auto& previous = b.mChildren[i];
        if (!child || !previous || !sameStaticSyntax(*child, *previous)) return false;
    }
    return true;
}

bool reusableRow(const SyntaxNode& next, const SyntaxNode& old, const RenderNode& row,
                 const std::vector<Align>& alignments) {
    const auto cells = row.children();
    if (cells.size() != alignments.size() || cells.size() != next.mChildren.size() ||
        !TableSyntaxNode::canShareRow(next, old)) return false;
    for (size_t i = 0; i < cells.size(); ++i) {
        const auto* a = next.mChildren[i].get();
        const auto* cell = dynamic_cast<const TableCellRenderNode*>(cells[i]);
        if (!cell || cell->alignment() != alignments[i] || cell->children().size() != 1) return false;
        const auto* paragraph = dynamic_cast<const ParagraphRenderNode*>(cell->children().front());
        if (!paragraph || paragraph->stableNodeId() != a->stableNodeId() ||
            !paragraph->paragraphTransaction() || !paragraph->supportsStructuralReuse()) return false;
    }
    return true;
}

}

bool TableSyntaxNode::canShareRow(const SyntaxNode& row, const SyntaxNode& prior) {
    return typeid(row) == typeid(TrSyntaxNode) && !row.mChildren.empty() && sameStaticSyntax(row, prior);
}

std::shared_ptr<SpecNode> TableSyntaxNode::buildSpecNode() {
    return buildTable(nullptr, {});
}

std::shared_ptr<SpecNode> TableSyntaxNode::buildWithPrevious(const TableSyntaxNode& prior,
                                                           std::shared_ptr<const RenderNode> rendered) {
    if (!rendered || mChildren.size() != 2 || prior.mChildren.size() != 2 || rendered->children().size() != 2 ||
        !getSourceRange().isValid() || getSourceRange().start != prior.getSourceRange().start ||
        !dynamic_cast<TheadSyntaxNode*>(mChildren[0].get()) || !dynamic_cast<TheadSyntaxNode*>(prior.mChildren[0].get()) ||
        !dynamic_cast<TbodySyntaxNode*>(mChildren[1].get()) ||
        !dynamic_cast<TbodySyntaxNode*>(prior.mChildren[1].get())) return {};
    if (mChildren[1]->mAttributes != prior.mChildren[1]->mAttributes) return {};
    for (const auto* table : {static_cast<const TableSyntaxNode*>(this), &prior}) {
        for (const auto& attribute : table->mAttributes) {
            if (attribute.first != "col_count" && attribute.first != "head_row_count" &&
                attribute.first != "body_row_count") return {};
        }
    }
    return buildTable(&prior, std::move(rendered));
}

std::shared_ptr<SpecNode> TableSyntaxNode::buildTable(const TableSyntaxNode* prior,
                                                    std::shared_ptr<const RenderNode> rendered) {
    size_t matched = 0;
    bool borrowed = false;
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
            // A changed or interactive row must not invalidate unrelated rows
            // after it. Only the uninterrupted prefix can lend column maxima.
            const auto matches = [&](size_t i) {
                if (!prior || section != mChildren[1]) return false;
                const auto& old = prior->mChildren[1]->mChildren;
                const auto rows = rendered->children()[1]->children();
                return i < old.size() && i < rows.size() && old[i] && rows[i] &&
                    reusableRow(*body->mChildren[i], *old[i], *rows[i], aligns);
            };
            for (size_t i = 0; i < body->mChildren.size(); ++i) {
                const auto& row = body->mChildren[i];
                if (!row) continue;
                if (matched + bodyCells.size() == i && matches(i)) {
                    borrowed = true;
                    if (matched == i) ++matched;
                    else bodyCells.emplace_back(); // Borrow this row at its original ordinal.
                    continue;
                }
                std::vector<std::shared_ptr<SpecNode>> cells;
                for (const auto& cell : row->mChildren) {
                    const std::shared_ptr<SpecNode> element = paragraphCell(cell, false);
                    if (element) cells.push_back(element);
                }
                if (!cells.empty()) bodyCells.push_back(std::move(cells));
            }
        }
    }
    auto element = std::make_shared<TableSpecNode>(std::move(aligns), std::move(headCells), std::move(bodyCells));
    if (borrowed) element->retainRows(std::move(rendered), matched);
    return bindSpecNode(element);
}

} // namespace md
