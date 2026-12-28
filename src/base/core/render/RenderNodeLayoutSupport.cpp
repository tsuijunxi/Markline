//
//  RenderNodeLayoutSupport.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "RenderNodeLayoutSupport.h"
#include "ParagraphRenderNode.h"

#include "InlineItem.h"
#include "InlineTextMeasurer.h"
#include "FriBidiResolver.h"
#include "Font.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace md {

const MarkdownLayoutStyle& RenderNodeLayoutSupport::style(const LayoutEnvironment& environment) {
    static const MarkdownLayoutStyle defaults;
    return environment.markdownStyle ? *environment.markdownStyle : defaults;
}

double RenderNodeLayoutSupport::lineHeight(const MeasureContext& context) {
    if (context.lineHeight > 0.0) return context.lineHeight;
    return std::max(1.0, context.fontSize > 0.0 ? context.fontSize * 18.0 / 14.0 : 18.0);
}

bool RenderNodeLayoutSupport::hasCustomMeasurement(const RenderNode& node) {
    if (node.hasCustomMeasurement()) return true;
    for (const auto& child : node.children()) if (child && hasCustomMeasurement(*child)) return true;
    return false;
}

bool RenderNodeLayoutSupport::isWhitespaceOnlyText(const RenderNode& object) {
    if (object.kind() != RenderNodeKind::Text || object.text().empty()) return false;
    for (unsigned char byte : object.text()) {
        if (!std::isspace(byte)) return false;
    }
    return true;
}

double RenderNodeLayoutSupport::paragraphSpacing(const LayoutEnvironment& environment) {
    const double naturalLineHeight = std::max(1.0, environment.fontSize > 0.0 ? environment.fontSize * 18.0 / 14.0 : 18.0);
    return naturalLineHeight * std::max(0.0, style(environment).typography.paragraphSpacingFactor);
}

double RenderNodeLayoutSupport::blockSpacingBefore(const RenderNode& child, const RenderNode* previous, const LayoutEnvironment& environment) {
    if (!previous) return 0.0;
    double spacing = child.headingLevel() > 0
        ? lineHeight(environment) * std::max(0.0, style(environment).typography.headingSpacingBeforeFactor)
        : 0.0;
    if (previous->kind() == RenderNodeKind::Table || previous->kind() == RenderNodeKind::CodeBlock) {
        spacing = std::max(spacing, paragraphSpacing(environment));
    }
    double previousSpacing = 0.0;
    if (previous->kind() == RenderNodeKind::Paragraph) {
        const auto& paragraph = static_cast<const ParagraphRenderNode&>(*previous);
        previousSpacing = paragraph.trailingSpacing(previous->hasResolvedEnvironment() ? previous->resolvedEnvironment() : environment);
    }
    // Merge neighboring margins; paragraph boxes already include their trailing space.
    return std::max(0.0, spacing - previousSpacing);
}

double RenderNodeLayoutSupport::visibleListMarkerWidth(const RenderNode& marker, const LayoutEnvironment& environment) {
    std::string visible = marker.text();
    while (!visible.empty() && std::isspace(static_cast<unsigned char>(visible.back()))) visible.pop_back();
    if (visible.empty() || visible.size() == marker.text().size()) return marker.intrinsicSize().maxContentWidth;
    const InlineTextMeasurer measurer(environment);
    const double measured = measurer.measureWidth(InlineItem::textRun(visible));
    return measured > 0.0 ? std::min(measured, marker.intrinsicSize().maxContentWidth) : marker.intrinsicSize().maxContentWidth;
}

void RenderNodeLayoutSupport::appendBlockDirectionText(const RenderNode& object, std::string& text) {
    if (object.semantic() == RenderSemantic::ListMarker) return;
    if (!object.text().empty()) text += object.text();
    for (const auto& child : object.children()) {
        if (child) appendBlockDirectionText(*child, text);
    }
}

bool RenderNodeLayoutSupport::resolvesRightToLeft(const RenderNode& object, const LayoutEnvironment& environment) {
    if (environment.rtl) return true;
    if (object.kind() == RenderNodeKind::CodeBlock && object.text().empty()) {
        // The block only needs the base direction. Before any non-ASCII
        // character, an ASCII letter is the first strong LTR character.
        // Preserve FriBidi's handling of isolates, marks and mixed scripts.
        bool ascii = true;
        for (const auto* line : object.children()) {
            if (!line || line->kind() != RenderNodeKind::Text || !line->children().empty() ||
                line->semantic() == RenderSemantic::ListMarker) { ascii = false; break; }
            for (unsigned char c : line->text()) {
                if (c >= 0x80) { ascii = false; break; }
                if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) return false;
            }
            if (!ascii) break;
        }
        if (ascii) return false;
    }
    std::string text;
    appendBlockDirectionText(object, text);
    if (text.empty()) return false;
    return FriBidiResolver().resolve(text).baseDirection == TextDirection::RightToLeft;
}

LayoutEnvironment RenderNodeLayoutSupport::codeTextEnvironment(LayoutEnvironment environment, const MarkdownLayoutStyle& markdownStyle) {
    const double scale = std::max(0.1, markdownStyle.typography.codeBlockFontScale);
    environment.fontName = "monospace";
    environment.fontStyle = Font::PLAIN;
    environment.fontSize *= scale;
    environment.codeCharWidth *= scale;
    if (environment.lineHeight > 0.0) environment.lineHeight *= scale;
    return environment;
}

size_t RenderNodeLayoutSupport::decimalDigitCount(size_t value) {
    size_t digits = 1;
    while (value >= 10) {
        value /= 10;
        ++digits;
    }
    return digits;
}

double RenderNodeLayoutSupport::codeLineNumberGutterWidth(size_t lineCount, const LayoutEnvironment& environment, const MarkdownLayoutStyle& markdownStyle) {
    if (!markdownStyle.showsCodeBlockLineNumbers) return 0.0;
    return static_cast<double>(decimalDigitCount(std::max<size_t>(1, lineCount)) + 2) * environment.codeCharWidth;
}

} // namespace md
