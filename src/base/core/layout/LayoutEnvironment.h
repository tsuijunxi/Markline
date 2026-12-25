//
//  LayoutEnvironment.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "Constants.h"
#include "CodeSyntaxColors.h"
#include "Font.h"

#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>

namespace md {

class Color;
class ParagraphLayoutRuntime;

struct LayoutInsets {
    double top = 0.0;
    double left = 0.0;
    double bottom = 0.0;
    double right = 0.0;

    LayoutInsets() = default;
    LayoutInsets(double top, double left, double bottom, double right) : top(top), left(left), bottom(bottom), right(right) {}
};

struct MarkdownTypographyStyle {
    std::array<double, 6> headingFontScales = {{1.5, 1.375, 1.25, 1.125, 1.0, 1.0}};
    double headingSpacingBeforeFactor = 1.0;
    double headingSpacingAfterFactor = 0.3;
    double paragraphSpacingFactor = 0.65;
    double codeBlockFontScale = 0.9;
};

struct MarkdownLayoutStyle {
    MarkdownTypographyStyle typography;

    uint32_t tableBackgroundRGBA = 0xffffffff;
    uint32_t tableHeaderBackgroundRGBA = 0xfff3f4f6;
    double tableBorderWidth = 1.0;
    std::shared_ptr<Color> tableBorderColor;
    LayoutInsets tableCellInsets = {5.0, 8.0, 5.0, 8.0};

    double quoteRuleWidth = 4.0;
    std::shared_ptr<Color> quoteRuleColor;
    std::shared_ptr<Color> quoteForegroundColor;
    LayoutInsets quoteContentInsets = {4.0, 8.0, 4.0, 0.0};

    std::shared_ptr<Color> codeBackgroundColor;
    LayoutInsets codeContentInsets;
    bool showsCodeBlockLineNumbers = true;
    bool showsCodeBlockLanguage = false;
    bool showsCodeBlockCopyButton = false;
    bool wrapsCodeBlockLines = false;
    uint32_t codeLineNumberRGBA = 0xff8b949e;
    // Indexed by CodeTokenKind; request-local colors, independent of system theme.
#define ML_DEFAULT_CODE_COLOR(kind, field, rgba) rgba,
    std::array<uint32_t, 10> codeTokenColors = {{ MARKLINE_CODE_COLOR_FIELDS(ML_DEFAULT_CODE_COLOR) }};
#undef ML_DEFAULT_CODE_COLOR
    double listLeftPadding = 0.0;

    std::shared_ptr<Color> linkForegroundColor;
    double underlineWidth = 1.0;
    double underlineBottomPaddingFactor = 1.0;
    std::shared_ptr<Color> underlineColor;
    double strikeThroughWidth = 1.0;
    std::shared_ptr<Color> strikeThroughColor;

    void normalize() {
        const auto metric = [](double value) {
            return std::isfinite(value) ? std::max(0.0, std::min(32768.0, value)) : 0.0;
        };
        const auto insets = [&](LayoutInsets& value) {
            value.top = metric(value.top);
            value.left = metric(value.left);
            value.bottom = metric(value.bottom);
            value.right = metric(value.right);
        };
        tableBorderWidth = metric(tableBorderWidth);
        quoteRuleWidth = metric(quoteRuleWidth);
        listLeftPadding = metric(listLeftPadding);
        underlineWidth = metric(underlineWidth);
        underlineBottomPaddingFactor = metric(underlineBottomPaddingFactor);
        strikeThroughWidth = metric(strikeThroughWidth);
        insets(tableCellInsets);
        insets(quoteContentInsets);
        insets(codeContentInsets);
    }
};

struct LayoutConstraints {
    double minWidth = 0.0;
    double maxWidth = 0.0;
    double minHeight = 0.0;
    double maxHeight = 0.0;
};

// The inherited, platform-neutral state used by measurement and layout.
struct LayoutEnvironment {
    LayoutConstraints constraints;

    std::string fontName = "Serif";
    double fontSize = 14.0;
    double scale = 1.0;
    double rasterScale = 1.0;
    double lineHeight = 0.0;
    double codeCharWidth = 8.0;
    int fontStyle = Font::PLAIN;

    Align alignment = Align::Natural;
    bool rtl = false;
    std::shared_ptr<Color> foreground = nullptr;
    std::shared_ptr<Color> background = nullptr;
    std::shared_ptr<const MarkdownLayoutStyle> markdownStyle;
    std::shared_ptr<ParagraphLayoutRuntime> paragraphLayoutRuntime;
    int reusableSourcePrefixEnd = -1;
};

using MeasureContext = LayoutEnvironment;
using LayoutContext = LayoutEnvironment;

} // namespace md
