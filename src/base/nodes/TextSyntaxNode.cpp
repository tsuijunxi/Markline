//
//  TextSyntaxNode.cpp
//  Markline
//
//  Created by tsuijunxi on 18/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "TextSyntaxNode.h"
#include "TextSpecNode.h"
#include "SpecNodeGroup.h"
#include "LineBreakSpecNode.h"
#include "InlineContent.h"
#include <algorithm>
#include <cctype>
#include <memory>

namespace md {

namespace {

bool isAsciiWhitespace(const std::string& text) {
    return !text.empty() && std::all_of(text.begin(), text.end(), [](unsigned char value) { return std::isspace(value); });
}

void appendTextElement(std::vector<std::shared_ptr<SpecNode>>& elements, const std::string& text, SourceRange sourceRange) {
    if (text.empty()) return;
    auto element = std::make_shared<TextSpecNode>(text);
    element->sourceRange = sourceRange;
    elements.push_back(std::move(element));
}

}

std::shared_ptr<SpecNode> TextSyntaxNode::buildSpecNode() {
    std::vector<std::shared_ptr<SpecNode>> elements;
    std::string segment;
    SourceRange segmentRange;
    const auto flushSegment = [&]() {
        appendTextElement(elements, segment, segmentRange);
        segment.clear();
        segmentRange = {};
    };

    for (const InlineItem& item : buildInlineItems(*this)) {
        if (item.type == InlineItemType::HardBreak) {
            flushSegment();
            auto lineBreak = LineBreakSpecNode::get();
            lineBreak->sourceRange = item.sourceRange;
            elements.push_back(std::move(lineBreak));
            continue;
        }
        if (item.type == InlineItemType::SoftBreak || (item.type == InlineItemType::Penalty && item.breakOpportunity.strength != BreakStrength::Avoid &&
             item.breakOpportunity.strength != BreakStrength::None)) {
            flushSegment();
            continue;
        }
        if (item.type != InlineItemType::TextRun && item.type != InlineItemType::Glue) continue;
        if (isAsciiWhitespace(item.text)) {
            flushSegment();
            appendTextElement(elements, item.text, item.sourceRange);
            continue;
        }
        if (item.sourceRange.isValid()) {
            if (!segmentRange.isValid()) segmentRange = item.sourceRange;
            else segmentRange.end = item.sourceRange.end;
        }
        segment += item.text;
    }
    flushSegment();

    std::shared_ptr<SpecNodeGroup> rowElement = std::make_shared<SpecNodeGroup>(elements);
    return bindSpecNode(rowElement->simplify());
}

std::string TextSyntaxNode::getRawContent() {
    return mName;
}


NodeCode TextSyntaxNode::getNodeCode() {
    return NodeCode::Text;
}

} // namespace md
