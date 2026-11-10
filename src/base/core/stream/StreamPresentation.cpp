//
//  StreamPresentation.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "StreamPresentation.h"

#include "SyntaxNode.h"
#include "FenceCodeSyntaxNode.h"
#include "ImageSyntaxNode.h"
#include "ParagraphSyntaxNode.h"
#include "HxxSyntaxNode.h"
#include "TableSyntaxNode.h"
#include "TrSyntaxNode.h"
#include "LiSyntaxNode.h"

#include <algorithm>

namespace md {
namespace {

size_t lineStart(const std::string& source, size_t offset) {
    if (offset == 0) return 0;
    const size_t newline = source.find_last_of("\r\n", std::min(offset, source.size()) - 1);
    return newline == std::string::npos ? 0 : newline + 1;
}

size_t nextLine(const std::string& source, size_t offset) {
    size_t newline = source.find_first_of("\r\n", offset);
    if (newline == std::string::npos) return newline;
    if (source[newline++] == '\r' && newline < source.size() && source[newline] == '\n') ++newline;
    return newline;
}

bool escaped(const std::string& source, size_t offset) {
    size_t slashes = 0;
    while (offset > 0 && source[--offset] == '\\') ++slashes;
    return slashes % 2 != 0;
}

bool blankLineAfter(const std::string& source, size_t offset) {
    const size_t next = nextLine(source, offset);
    if (next == std::string::npos) return false;
    size_t cursor = next;
    while (cursor < source.size() && (source[cursor] == ' ' || source[cursor] == '\t')) ++cursor;
    return cursor < source.size() && (source[cursor] == '\r' || source[cursor] == '\n');
}

bool setextCandidate(const std::string& source, size_t start) {
    char marker = 0;
    for (size_t cursor = start; cursor < source.size(); ++cursor) {
        const char byte = source[cursor];
        if (byte == ' ' || byte == '\t' || (marker == 0 && byte == '>')) continue;
        if (byte != '=' && byte != '-') return false;
        if (marker != 0 && byte != marker) return false;
        marker = byte;
    }
    return marker != 0;
}

void defer(StreamPresentationBoundary& boundary, size_t offset, StreamPresentationWait reason) {
    if (offset < boundary.sourceEnd) {
        boundary.sourceEnd = offset;
        boundary.wait = reason;
    }
}

bool verbatim(SyntaxNode& node) {
    return node.getNodeCode() == NodeCode::Code || dynamic_cast<FenceCodeSyntaxNode*>(&node);
}

// The parser has already consumed resolved links. A remaining nonempty bracketed
// label may still become a shortcut reference when a later definition arrives.
bool unresolvedReference(const std::string& source, size_t start, size_t end) {
    bool content = false;
    for (size_t cursor = start + 1; cursor < end; ++cursor) {
        const char byte = source[cursor];
        if (byte == '\\' && cursor + 1 < end) { ++cursor; content = true; continue; }
        if ((byte == '\r' || byte == '\n') && blankLineAfter(source, cursor)) return false;
        if (byte == ']') return content;
        if (byte != ' ' && byte != '\t' && byte != '\r' && byte != '\n') content = true;
    }
    return false;
}

void references(const std::string& source, SyntaxNode& node, size_t unitStart, size_t unitEnd, StreamPresentationBoundary& boundary) {
    if (verbatim(node) || node.getNodeCode() == NodeCode::Extension) return;
    const SourceRange range = node.getSourceRange();
    if (node.getNodeCode() == NodeCode::Link || dynamic_cast<ImageSyntaxNode*>(&node)) {
        // Reference definitions are document-scoped and may lie beyond the visible
        // prefix. Keep these elements pending until finish, including resolved ones.
        if (range.isValid() && range.end > range.start && static_cast<size_t>(range.end) <= source.size() && source[range.start] != '<' && source[range.end - 1] == ']') defer(boundary, unitStart, StreamPresentationWait::Reference);
        return;
    }
    if (range.isValid() && (dynamic_cast<ParagraphSyntaxNode*>(&node) || dynamic_cast<HxxSyntaxNode*>(&node) || dynamic_cast<TrSyntaxNode*>(&node) || dynamic_cast<LiSyntaxNode*>(&node))) {
        unitStart = lineStart(source, static_cast<size_t>(range.start));
        unitEnd = std::min(source.size(), static_cast<size_t>(range.end));
    }
    if (unitStart >= boundary.sourceEnd) return;
    if (node.getNodeCode() == NodeCode::Text && !node.textSourceIsAtomic() && range.isValid()) {
        const size_t end = std::min(source.size(), static_cast<size_t>(range.end));
        size_t close = source.find(']', static_cast<size_t>(range.start));
        while (close != std::string::npos && close < unitEnd && escaped(source, close)) close = source.find(']', close + 1);
        if (close == std::string::npos || close >= unitEnd) return;
        for (size_t cursor = static_cast<size_t>(range.start); cursor < end; ++cursor) {
            if (source[cursor] == '[' && !escaped(source, cursor) && unresolvedReference(source, cursor, unitEnd)) {
                defer(boundary, unitStart, StreamPresentationWait::Reference);
                return;
            }
        }
    }
    for (const auto& child : node.mChildren) if (child) references(source, *child, unitStart, unitEnd, boundary);
}

void openBlocks(const std::string& source, SyntaxNode& node, bool open, StreamPresentationBoundary& boundary) {
    const SourceRange range = node.getSourceRange();
    const bool inlineListItem = dynamic_cast<LiSyntaxNode*>(&node) && std::any_of(node.mChildren.begin(), node.mChildren.end(), [](const std::shared_ptr<SyntaxNode>& child) {
        return child && child->getNodeType() != SyntaxNodeType::SyntaxNodeTypeBlock && !verbatim(*child) && !dynamic_cast<TableSyntaxNode*>(child.get());
    });
    if (open && range.isValid() && (dynamic_cast<ParagraphSyntaxNode*>(&node) || inlineListItem) && !blankLineAfter(source, static_cast<size_t>(range.end))) {
        // Even a multiline paragraph can become a Setext heading on the next line.
        defer(boundary, lineStart(source, static_cast<size_t>(range.start)), StreamPresentationWait::Paragraph);
    }
    if (open && range.isValid() && dynamic_cast<HxxSyntaxNode*>(&node)) {
        const size_t delimiter = nextLine(source, static_cast<size_t>(range.end));
        if (delimiter != std::string::npos && delimiter < source.size() && nextLine(source, delimiter) == std::string::npos && setextCandidate(source, delimiter)) defer(boundary, lineStart(source, static_cast<size_t>(range.start)), StreamPresentationWait::Line);
    }
    if (dynamic_cast<TableSyntaxNode*>(&node) && range.isValid()) {
        const size_t start = lineStart(source, static_cast<size_t>(range.start));
        const size_t delimiter = nextLine(source, start);
        if (delimiter == std::string::npos || nextLine(source, delimiter) == std::string::npos) defer(boundary, start, StreamPresentationWait::TableHeader);
    }
    if (verbatim(node) || node.getNodeCode() == NodeCode::Link || dynamic_cast<ImageSyntaxNode*>(&node)) return;
    size_t last = node.mChildren.size();
    while (last > 0 && (!node.mChildren[last - 1] || node.mChildren[last - 1]->getNodeCode() == NodeCode::Extension)) --last;
    for (size_t index = 0; index < last; ++index) {
        if (node.mChildren[index]) openBlocks(source, *node.mChildren[index], open && index + 1 == last, boundary);
    }
}

bool trimPrefix(SyntaxNode& node, int end) {
    const SourceRange range = node.getSourceRange();
    if (!range.isValid()) return false;
    if (range.end <= end) return true;
    if (node.getNodeCode() == NodeCode::Text) {
        if (node.textSourceIsAtomic() || range.end - range.start != static_cast<int>(node.getName().size())) return false;
        node.setName(node.getName().substr(0, static_cast<size_t>(std::max(0, end - range.start))));
    }
    auto& children = node.mChildren;
    children.erase(std::remove_if(children.begin(), children.end(), [end](const std::shared_ptr<SyntaxNode>& child) {
        return child && child->getSourceRange().isValid() && child->getSourceRange().start >= end;
    }), children.end());
    for (const auto& child : children) if (child && !trimPrefix(*child, end)) return false;
    node.setSourceRange({std::min(range.start, end), end});
    return true;
}

} // namespace

StreamPresentationBoundary StreamPresentation::analyze(const std::string& source, const std::shared_ptr<SyntaxNode>& root) {
    StreamPresentationBoundary boundary;
    boundary.sourceEnd = source.size();
    if (!root || source.empty()) return boundary;
    // A partial line may still be an opener, closing fence, task marker, table
    // delimiter, HTML token, entity or escape. Let the existing parser decide it.
    const size_t tail = lineStart(source, source.size());
    if (tail < source.size()) defer(boundary, tail, StreamPresentationWait::Line);
    openBlocks(source, *root, true, boundary);
    references(source, *root, 0, source.size(), boundary);
    return boundary;
}

std::shared_ptr<SyntaxNode> StreamPresentation::prefixRoot(const std::shared_ptr<SyntaxNode>& root, size_t end, const std::shared_ptr<MLBuildParam>& param) {
    if (!root) return {};
    try {
        auto prefix = root->cloneWithBuildParam(param);
        if (!trimPrefix(*prefix, static_cast<int>(end))) return {};
        prefix->finalizeSubtreeIdentity();
        return prefix;
    } catch (const UnsupportedSyntaxNodeClone&) {
        return {};
    }
}

} // namespace md
