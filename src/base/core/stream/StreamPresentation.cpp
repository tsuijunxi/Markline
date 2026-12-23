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
#include <cctype>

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

size_t blankLine(const std::string& source, size_t offset) {
    size_t line = nextLine(source, offset);
    while (line != std::string::npos && line < source.size()) {
        size_t cursor = source.find_first_not_of(" \t", line);
        if (cursor != std::string::npos && (source[cursor] == '\r' || source[cursor] == '\n')) return line;
        line = nextLine(source, line);
    }
    return std::string::npos;
}

void defer(StreamPresentationBoundary& boundary, size_t offset, StreamPresentationWait reason) {
    if (offset < boundary.sourceEnd) {
        boundary.sourceEnd = offset;
        boundary.wait = reason;
    }
}

// MD4C can emit a trailing empty fence before any body text has a source span.
// Such a node cannot be safely kept or removed by range-based AST clipping.
const SyntaxNode* trailingUnmappedFence(const SyntaxNode& node) {
    if (dynamic_cast<const FenceCodeSyntaxNode*>(&node) && !node.getSourceRange().isValid() &&
        node.mAttributes.find("fence-char") != node.mAttributes.end()) return &node;
    for (auto child = node.mChildren.rbegin(); child != node.mChildren.rend(); ++child) {
        if (*child) return trailingUnmappedFence(**child);
    }
    return nullptr;
}

bool verbatim(SyntaxNode& node) {
    return node.getNodeCode() == NodeCode::Code || dynamic_cast<FenceCodeSyntaxNode*>(&node);
}

// An EOF reference definition can still grow its destination. It must not
// resolve earlier images against a URL prefix before newline/finish.
bool referenceDefinitionTail(const std::string& source, size_t start) {
    size_t cursor = start;
    while (cursor < source.size()) {
        while (cursor < source.size() && (source[cursor] == ' ' || source[cursor] == '\t')) ++cursor;
        if (cursor < source.size() && source[cursor] == '>') { ++cursor; continue; }
        break;
    }
    if (cursor + 1 < source.size() && (source[cursor] == '-' || source[cursor] == '+' || source[cursor] == '*') && source[cursor + 1] == ' ')
        cursor += 2;
    else {
        size_t digits = cursor;
        while (digits < source.size() && std::isdigit(static_cast<unsigned char>(source[digits]))) ++digits;
        if (digits > cursor && digits + 1 < source.size() && (source[digits] == '.' || source[digits] == ')') && source[digits + 1] == ' ')
            cursor = digits + 2;
    }
    while (cursor < source.size() && (source[cursor] == ' ' || source[cursor] == '\t')) ++cursor;
    if (cursor >= source.size() || source[cursor] != '[') return false;
    const size_t label = ++cursor;
    for (; cursor < source.size(); ++cursor) {
        if (source[cursor] == '\\') { ++cursor; continue; }
        if (source[cursor] == ']') return cursor > label && cursor + 1 < source.size() && source[cursor + 1] == ':';
    }
    return false;
}

bool literalTail(SyntaxNode& node, size_t offset) {
    const SourceRange range = node.getSourceRange();
    if (range.isValid() && range.start <= static_cast<int>(offset) && range.end > static_cast<int>(offset) &&
        (node.getNodeCode() == NodeCode::Code || node.getNodeCode() == NodeCode::Extension ||
         dynamic_cast<const FenceCodeSyntaxNode*>(&node) || node.isCustomContainer())) return true;
    for (const auto& child : node.mChildren) if (child && literalTail(*child, offset)) return true;
    return false;
}

// A parser text span may start at '<' while its escaping slash belongs to
// the preceding source span. Check original source, not only this node's range.
bool escapedMarkup(const std::string& source, size_t offset) {
    size_t slashes = 0;
    while (offset > 0 && source[offset-1] == '\\') { ++slashes; --offset; }
    return (slashes & 1) != 0;
}

// HTML image syntax can span chunks inside a quoted src attribute. A '>' in
// an attribute value is not the end of the tag. Registered custom names use the
// same rule; unregistered angle text keeps its existing literal interpretation.
// Complete tags stay with MD4C.
bool incompleteTag(const std::string& source, size_t start, const std::string& tag, bool closingAllowed = false) {
    size_t cursor = start + 1;
    if (closingAllowed && cursor < source.size() && source[cursor] == '/') ++cursor;
    for (char expected : tag) {
        if (cursor == source.size()) return true;
        if (std::tolower(static_cast<unsigned char>(source[cursor++])) != expected) return false;
    }
    if (cursor == source.size()) return true;
    if (!std::isspace(static_cast<unsigned char>(source[cursor])) && source[cursor] != '/' && source[cursor] != '>') return false;
    char quote = 0;
    for (; cursor < source.size(); ++cursor) {
        const char ch = source[cursor];
        if (quote) { if (ch == quote) quote = 0; }
        else if (ch == '\'' || ch == '"') quote = ch;
        else if (ch == '>') return false;
    }
    return true;
}

// Ordinary text may be reclassified by a later chunk. Show the current parse
// instead of holding every following block behind a document-scoped reference.
// Only incomplete inline link/image syntax is withheld, to avoid flashing URLs.
void pendingInline(const std::string& source, SyntaxNode& node, size_t unitStart, StreamPresentationBoundary& boundary,
    const std::vector<std::string>& customHtmlTags) {
    if (verbatim(node) || node.getNodeCode() == NodeCode::Extension ||
        node.getNodeCode() == NodeCode::Link || dynamic_cast<ImageSyntaxNode*>(&node)) return;
    const SourceRange range = node.getSourceRange();
    if (range.isValid() && (dynamic_cast<ParagraphSyntaxNode*>(&node) || dynamic_cast<HxxSyntaxNode*>(&node) || dynamic_cast<TrSyntaxNode*>(&node) || dynamic_cast<LiSyntaxNode*>(&node)))
        unitStart = lineStart(source, static_cast<size_t>(range.start));
    if (node.getNodeCode() == NodeCode::Text && !node.textSourceIsAtomic() && range.isValid()) {
        const size_t end = std::min(source.size(), static_cast<size_t>(range.end));
        for (size_t cursor = static_cast<size_t>(range.start); cursor < end; ++cursor) {
            if (source[cursor] == '\\') { ++cursor; continue; }
            if (source[cursor] == '<' && !escapedMarkup(source,cursor) && (incompleteTag(source, cursor, "img") ||
                std::any_of(customHtmlTags.begin(), customHtmlTags.end(), [&](const std::string& tag) {
                    return incompleteTag(source, cursor, tag, true);
                }))) {
                defer(boundary, unitStart, StreamPresentationWait::Inline);
                return;
            }
            if (source[cursor] != '[') continue;
            const size_t close = source.find(']', cursor + 1);
            // A blank line terminates an unfinished inline construct; publish its
            // ordinary literal interpretation rather than blocking later paragraphs.
            const size_t blank = blankLine(source, cursor);
            if (blank != std::string::npos && (close == std::string::npos || blank < close)) continue;
            // A closed reference is readable even before its definition arrives.
            // An explicit destination still present in a Text node is incomplete.
            if (close == std::string::npos ||
                (close + 1 == source.size() && cursor > 0 && source[cursor - 1] == '!') ||
                (close + 1 < source.size() && source[close + 1] == '(' && blank == std::string::npos)) {
                defer(boundary, unitStart, StreamPresentationWait::Inline);
                return;
            }
        }
    }
    for (const auto& child : node.mChildren) if (child) pendingInline(source, *child, unitStart, boundary, customHtmlTags);
}

void pendingBlockContent(const std::string& source, SyntaxNode& node, StreamPresentationBoundary& boundary) {
    const SourceRange range = node.getSourceRange();
    if (const auto* fence = dynamic_cast<FenceCodeSyntaxNode*>(&node)) {
        // A line containing only a possible closing marker must not flash as
        // code while the remaining closing backticks/tildes are arriving.
        const size_t tail = lineStart(source, source.size());
        const size_t marker = source.find_first_not_of(" ", tail);
        const auto character = fence->mAttributes.find("fence-char");
        if (range.isValid() && static_cast<size_t>(range.start) <= tail && static_cast<size_t>(range.end) > tail &&
            marker != std::string::npos && marker - tail <= 3 && character != fence->mAttributes.end() &&
            !character->second.empty() && source[marker] == character->second.front() &&
            source.find_first_not_of(character->second.front(), marker) == std::string::npos)
            defer(boundary, tail, StreamPresentationWait::Line);
        return;
    }
    const bool table = dynamic_cast<TableSyntaxNode*>(&node);
    // Fenced bodies are literal text: an unterminated body line is already
    // displayable. Tables still require complete rows to stabilize cell syntax.
    if (range.isValid() && table) {
        const size_t tail = lineStart(source, source.size());
        if (tail < source.size() && static_cast<size_t>(range.end) > tail)
            defer(boundary, tail, StreamPresentationWait::Line);
        const size_t start = lineStart(source, static_cast<size_t>(range.start));
        const size_t delimiter = nextLine(source, start);
        if (delimiter == std::string::npos || nextLine(source, delimiter) == std::string::npos)
            defer(boundary, start, StreamPresentationWait::TableHeader);
        return;
    }
    for (const auto& child : node.mChildren) if (child) pendingBlockContent(source, *child, boundary);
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

StreamPresentationBoundary StreamPresentation::analyze(const std::string& source, const std::shared_ptr<SyntaxNode>& root,
    const std::vector<std::string>& customHtmlTags) {
    StreamPresentationBoundary boundary;
    boundary.sourceEnd = source.size();
    if (!root || source.empty()) return boundary;
    const size_t tail = lineStart(source, source.size());
    const size_t marker = source.find_first_not_of(" \t", tail);
    if (marker != std::string::npos && (source.compare(marker, 3, "```") == 0 || source.compare(marker, 3, "~~~") == 0))
        defer(boundary, tail, StreamPresentationWait::Line);
    if (const auto* fence = trailingUnmappedFence(*root)) {
        const auto markerChar = fence->mAttributes.find("fence-char");
        if (!markerChar->second.empty() && source.find(std::string(3, markerChar->second.front()), tail) != std::string::npos)
            defer(boundary, tail, StreamPresentationWait::Line);
    }
    if (tail < source.size() && referenceDefinitionTail(source, tail) && !literalTail(*root, source.size() - 1))
        defer(boundary, tail, StreamPresentationWait::Line);
    pendingBlockContent(source, *root, boundary);
    pendingInline(source, *root, 0, boundary, customHtmlTags);
    return boundary;
}

std::shared_ptr<SyntaxNode> StreamPresentation::prefixRoot(const std::shared_ptr<SyntaxNode>& root, size_t end, const std::shared_ptr<MLBuildParam>& param, const std::string& source) {
    const size_t tail = lineStart(source, source.size());
    if (!root || trailingUnmappedFence(*root) || (end <= tail && referenceDefinitionTail(source, tail))) return {};
    // Reference definitions affect earlier nodes; clipping the resolved AST is
    // insufficient. Reparse the prefix without the unfinished definition.
    // The builder reparses the prefix with the same configured parser when the
    // trailing fence has no range; never publish a clipped AST containing its shell.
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
