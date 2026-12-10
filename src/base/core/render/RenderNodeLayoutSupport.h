//
//  RenderNodeLayoutSupport.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "RenderNode.h"

namespace md {

class RenderNodeLayoutSupport final {
public:
    static const MarkdownLayoutStyle& style(const LayoutEnvironment& environment);
    static double lineHeight(const MeasureContext& context);
    static bool hasCustomMeasurement(const RenderNode& node);
    static bool isWhitespaceOnlyText(const RenderNode& object);
    static double paragraphSpacing(const LayoutEnvironment& environment);
    static double blockSpacingBefore(const RenderNode& child, const RenderNode* previous, const LayoutEnvironment& environment);
    static double visibleListMarkerWidth(const RenderNode& marker, const LayoutEnvironment& environment);
    static bool resolvesRightToLeft(const RenderNode& object, const LayoutEnvironment& environment);
    static LayoutEnvironment codeTextEnvironment(LayoutEnvironment environment, const MarkdownLayoutStyle& style);
    static size_t decimalDigitCount(size_t value);
    static double codeLineNumberGutterWidth(size_t lineCount, const LayoutEnvironment& environment, const MarkdownLayoutStyle& style);

private:
    static void appendBlockDirectionText(const RenderNode& object, std::string& text);
};

} // namespace md
