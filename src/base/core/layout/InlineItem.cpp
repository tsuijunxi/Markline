//
//  InlineItem.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "InlineItem.h"
#include <algorithm>

namespace md {

SourceRange InlineItem::sourceRangeForTextRange(size_t start, size_t end) const {
    if (start >= end || end > text.size()) return {};
    if (textSourceRanges.empty()) {
        if (!sourceRange.isValid()) return {};
        return {sourceRange.start + static_cast<int>(start), sourceRange.start + static_cast<int>(end)};
    }
    if (textSourceRanges.size() != text.size()) return {};
    SourceRange result;
    for (size_t index = start; index < end; ++index) {
        const SourceRange range = textSourceRanges[index];
        if (!range.isValid()) return {};
        if (!result.isValid()) result = range;
        else {
            result.start = std::min(result.start, range.start);
            result.end = std::max(result.end, range.end);
        }
    }
    return result;
}

InlineItem InlineItem::sliceText(size_t start, size_t end) const {
    InlineItem result;
    start = std::min(start, text.size());
    end = std::max(start, std::min(end, text.size()));
    result.text = text.substr(start, end - start);
    result.type = type;
    result.width = width;
    result.height = height;
    result.depth = depth;
    result.breakOpportunity = breakOpportunity;
    result.role = role;
    result.url = url;
    result.taskMark = taskMark;
    result.style = style;
    result.stableNodeId = stableNodeId;
    result.interactionOwnerId = interactionOwnerId;
    result.metadata = metadata;
    result.sourceRange = sourceRangeForTextRange(start, end);
    if (textSourceRanges.size() == text.size()) {
        result.textSourceRanges.assign(textSourceRanges.begin() + start, textSourceRanges.begin() + end);
    }
    return result;
}

bool InlineStyle::operator==(const InlineStyle& other) const {
    return bold == other.bold && italic == other.italic &&
           strikethrough == other.strikethrough && underline == other.underline &&
           code == other.code && scriptPosition == other.scriptPosition;
}

double InlineStyle::fontScale() const {
    return scriptPosition == InlineScriptPosition::Normal ? 1.0 : 0.75;
}

double InlineStyle::baselineOffset(double lineHeight) const {
    switch (scriptPosition) {
        case InlineScriptPosition::Superscript: return lineHeight * -0.25;
        case InlineScriptPosition::Subscript: return lineHeight * 0.15;
        case InlineScriptPosition::Normal: return 0.0;
    }
    return 0.0;
}

InlineItem InlineItem::textRun(const std::string& text, SourceRange sourceRange) {
    InlineItem item;
    item.type = InlineItemType::TextRun;
    item.text = text;
    item.sourceRange = sourceRange;
    return item;
}

InlineItem InlineItem::glue(double width, SourceRange sourceRange) {
    InlineItem item;
    item.type = InlineItemType::Glue;
    item.width = width;
    item.sourceRange = sourceRange;
    return item;
}

InlineItem InlineItem::penalty(const BreakOpportunity& opportunity, SourceRange sourceRange) {
    InlineItem item;
    item.type = InlineItemType::Penalty;
    item.breakOpportunity = opportunity;
    item.sourceRange = sourceRange;
    return item;
}

InlineItem InlineItem::softBreak(SourceRange sourceRange) {
    InlineItem item;
    item.type = InlineItemType::SoftBreak;
    item.sourceRange = sourceRange;
    return item;
}

InlineItem InlineItem::hardBreak(SourceRange sourceRange) {
    InlineItem item;
    item.type = InlineItemType::HardBreak;
    item.sourceRange = sourceRange;
    return item;
}

std::vector<InlineItem> InlineItemBuilder::fromText(const std::string& text, int sourceOffset) {
    std::vector<InlineItem> items;
    if (text.empty()) return items;

    const auto appendText = [&](size_t start, size_t end) {
        if (end <= start) return;
        items.push_back(InlineItem::textRun(text.substr(start, end - start), {sourceOffset + static_cast<int>(start), sourceOffset + static_cast<int>(end)}));
    };

    size_t segmentStart = 0;
    for (size_t offset = 0; offset < text.size(); ++offset) {
        const char byte = text[offset];
        const bool unicodeSeparator = byte == '\xe2' && text.size() - offset >= 3 &&
            text[offset + 1] == '\x80' && (text[offset + 2] == '\xa8' || text[offset + 2] == '\xa9');
        if (byte != '\n' && byte != '\t' && !unicodeSeparator) continue;
        appendText(segmentStart, offset);
        const size_t end = offset + (unicodeSeparator ? 3 : 1);
        const SourceRange range = {sourceOffset + static_cast<int>(offset), sourceOffset + static_cast<int>(end)};
        if (byte == '\n' || unicodeSeparator) {
            items.push_back(InlineItem::hardBreak(range));
        } else {
            InlineItem glueItem = InlineItem::glue(4.0, range);
            glueItem.text = "\t";
            items.push_back(std::move(glueItem));
        }
        segmentStart = end;
        offset = end - 1;
    }
    appendText(segmentStart, text.size());

    return items;
}

}
