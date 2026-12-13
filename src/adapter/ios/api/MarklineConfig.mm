//
//  MarklineConfig.mm
//  Markline
//
//  Created by tsuijunxi on 2026/6/15.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MarklineConfig.h"
#include "CodeSyntaxColors.h"
#include "CodeSyntax.h"
#import "MLLayoutConfig.h"
#import "ValueBridge.h"
#import "Insets.h"
#import "MarklineEngineInternal.h"

@implementation MarklineStyle

- (instancetype)init {
    if ((self = [super init])) {
        // Table
        _tableBackgroundColor = 0xffffffff;
        _tableHeaderBackgroundColor = 0xfff3f4f6;
        _tableBorderWidth = 1.0;
        _tableBorderColor = [UIColor colorWithRed:0xdf / 255.0 green:0xe2 / 255.0 blue:0xe5 / 255.0 alpha:1.0];
        _tableCellInsets = UIEdgeInsetsMake(5, 8, 5, 8);

        // Quote
        _quoteLeftRuleWidth = 4.0;
        _quoteLeftRuleBackgroundColor = [UIColor colorWithRed:0xdf / 255.0 green:0xe2 / 255.0 blue:0xe5 / 255.0 alpha:1.0];
        _quoteContentInsets = UIEdgeInsetsMake(4, 8, 4, 0);
        _quoteForegroundColor = [UIColor colorWithRed:0x99 / 255.0 green:0x99 / 255.0 blue:0x99 / 255.0 alpha:1.0];

        // Link
        _linkForegroundColor = [UIColor colorWithRed:0x3f / 255.0 green:0x5c / 255.0 blue:0xd4 / 255.0 alpha:1.0];

        // Code appearance
        _codeBackgroundColor = [UIColor colorWithRed:0xdf / 255.0 green:0xe2 / 255.0 blue:0xe5 / 255.0 alpha:1.0];
        _codeContentInsets = UIEdgeInsetsMake(0, 0, 0, 0);

        // Code block layout and controls
        _showsCodeBlockLineNumbers = YES;
        _codeLineNumberColor = 0xff8b949e;

        // Code syntax colors
#define ML_INIT_CODE_COLOR(kind, field, rgba) _##field = rgba;
        MARKLINE_CODE_COLOR_FIELDS(ML_INIT_CODE_COLOR)
#undef ML_INIT_CODE_COLOR

        // List
        _listLeftPadding = 0.0;

        // Strikethrough
        _strikeThroughBorderWidth = 1.0;
        _strikeThroughColor = [UIColor colorWithRed:0x00 / 255.0 green:0x00 / 255.0 blue:0x00 / 255.0 alpha:1.0];

        // Underline
        _underlineBorderWidth = 1.0;
        _underlineBottomPaddingFactor = 1.0;
        _underlineColor = [UIColor colorWithRed:0x00 / 255.0 green:0x00 / 255.0 blue:0x00 / 255.0 alpha:1.0];
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    MarklineStyle *copy = [[[self class] allocWithZone:zone] init];
    // Table
    copy.tableBackgroundColor = self.tableBackgroundColor;
    copy.tableHeaderBackgroundColor = self.tableHeaderBackgroundColor;
    copy.tableBorderWidth = self.tableBorderWidth;
    copy.tableBorderColor = self.tableBorderColor;
    copy.tableCellInsets = self.tableCellInsets;

    // Quote
    copy.quoteLeftRuleWidth = self.quoteLeftRuleWidth;
    copy.quoteLeftRuleBackgroundColor = self.quoteLeftRuleBackgroundColor;
    copy.quoteContentInsets = self.quoteContentInsets;
    copy.quoteForegroundColor = self.quoteForegroundColor;

    // Link
    copy.linkForegroundColor = self.linkForegroundColor;

    // Code appearance
    copy.codeBackgroundColor = self.codeBackgroundColor;
    copy.codeContentInsets = self.codeContentInsets;

    // Code block layout and controls
    copy.showsCodeBlockLineNumbers = self.showsCodeBlockLineNumbers;
    copy.showsCodeBlockLanguage = self.showsCodeBlockLanguage;
    copy.showsCodeBlockCopyButton = self.showsCodeBlockCopyButton;
    copy.wrapsCodeBlockLines = self.wrapsCodeBlockLines;
    copy.codeLineNumberColor = self.codeLineNumberColor;

    // Code syntax colors
#define ML_COPY_CODE_COLOR(kind, field, rgba) copy.field = self.field;
    MARKLINE_CODE_COLOR_FIELDS(ML_COPY_CODE_COLOR)
#undef ML_COPY_CODE_COLOR

    // List
    copy.listLeftPadding = self.listLeftPadding;

    // Strikethrough
    copy.strikeThroughBorderWidth = self.strikeThroughBorderWidth;
    copy.strikeThroughColor = self.strikeThroughColor;

    // Underline
    copy.underlineBorderWidth = self.underlineBorderWidth;
    copy.underlineBottomPaddingFactor = self.underlineBottomPaddingFactor;
    copy.underlineColor = self.underlineColor;
    return copy;
}

- (md::MarkdownLayoutStyle)coreStyle {
    md::MarkdownLayoutStyle style;
    // Table
    style.tableBackgroundRGBA = self.tableBackgroundColor;
    style.tableHeaderBackgroundRGBA = self.tableHeaderBackgroundColor;
    style.tableBorderWidth = self.tableBorderWidth;
    style.tableBorderColor = md::ValueBridge::color(self.tableBorderColor);
    style.tableCellInsets = {self.tableCellInsets.top, self.tableCellInsets.left, self.tableCellInsets.bottom, self.tableCellInsets.right};

    // Quote
    style.quoteRuleWidth = self.quoteLeftRuleWidth;
    style.quoteRuleColor = md::ValueBridge::color(self.quoteLeftRuleBackgroundColor);
    style.quoteContentInsets = {self.quoteContentInsets.top, self.quoteContentInsets.left, self.quoteContentInsets.bottom, self.quoteContentInsets.right};
    style.quoteForegroundColor = md::ValueBridge::color(self.quoteForegroundColor);

    // Link
    style.linkForegroundColor = md::ValueBridge::color(self.linkForegroundColor);

    // Code appearance
    style.codeBackgroundColor = md::ValueBridge::color(self.codeBackgroundColor);
    style.codeContentInsets = {self.codeContentInsets.top, self.codeContentInsets.left, self.codeContentInsets.bottom, self.codeContentInsets.right};

    // Code block layout and controls
    style.showsCodeBlockLineNumbers = self.showsCodeBlockLineNumbers;
    style.showsCodeBlockLanguage = self.showsCodeBlockLanguage;
    style.showsCodeBlockCopyButton = self.showsCodeBlockCopyButton;
    style.wrapsCodeBlockLines = self.wrapsCodeBlockLines;
    style.codeLineNumberRGBA = self.codeLineNumberColor;

    // Code syntax colors
#define ML_TO_CORE_CODE_COLOR(kind, field, rgba) style.codeTokenColors[static_cast<size_t>(md::CodeTokenKind::kind)] = self.field;
    MARKLINE_CODE_COLOR_FIELDS(ML_TO_CORE_CODE_COLOR)
#undef ML_TO_CORE_CODE_COLOR

    // List
    style.listLeftPadding = self.listLeftPadding;

    // Strikethrough
    style.strikeThroughWidth = self.strikeThroughBorderWidth;
    style.strikeThroughColor = md::ValueBridge::color(self.strikeThroughColor);

    // Underline
    style.underlineWidth = self.underlineBorderWidth;
    style.underlineBottomPaddingFactor = self.underlineBottomPaddingFactor;
    style.underlineColor = md::ValueBridge::color(self.underlineColor);
    return style;
}

+ (instancetype)styleWithCoreStyle:(const md::MarkdownLayoutStyle&)style {
    MarklineStyle *result = [[self alloc] init];
    // Table
    result.tableBackgroundColor = style.tableBackgroundRGBA;
    result.tableHeaderBackgroundColor = style.tableHeaderBackgroundRGBA;
    result.tableBorderWidth = style.tableBorderWidth;
    result.tableBorderColor = md::ValueBridge::color(style.tableBorderColor);
    result.tableCellInsets = UIEdgeInsetsMake(style.tableCellInsets.top, style.tableCellInsets.left, style.tableCellInsets.bottom, style.tableCellInsets.right);

    // Quote
    result.quoteLeftRuleWidth = style.quoteRuleWidth;
    result.quoteLeftRuleBackgroundColor = md::ValueBridge::color(style.quoteRuleColor);
    result.quoteContentInsets = UIEdgeInsetsMake(style.quoteContentInsets.top, style.quoteContentInsets.left, style.quoteContentInsets.bottom, style.quoteContentInsets.right);
    result.quoteForegroundColor = md::ValueBridge::color(style.quoteForegroundColor);

    // Link
    result.linkForegroundColor = md::ValueBridge::color(style.linkForegroundColor);

    // Code appearance
    result.codeBackgroundColor = md::ValueBridge::color(style.codeBackgroundColor);
    result.codeContentInsets = UIEdgeInsetsMake(style.codeContentInsets.top, style.codeContentInsets.left, style.codeContentInsets.bottom, style.codeContentInsets.right);

    // Code block layout and controls
    result.showsCodeBlockLineNumbers = style.showsCodeBlockLineNumbers;
    result.showsCodeBlockLanguage = style.showsCodeBlockLanguage;
    result.showsCodeBlockCopyButton = style.showsCodeBlockCopyButton;
    result.wrapsCodeBlockLines = style.wrapsCodeBlockLines;
    result.codeLineNumberColor = style.codeLineNumberRGBA;

    // Code syntax colors
#define ML_FROM_CORE_CODE_COLOR(kind, field, rgba) result.field = style.codeTokenColors[static_cast<size_t>(md::CodeTokenKind::kind)];
    MARKLINE_CODE_COLOR_FIELDS(ML_FROM_CORE_CODE_COLOR)
#undef ML_FROM_CORE_CODE_COLOR

    // List
    result.listLeftPadding = style.listLeftPadding;

    // Strikethrough
    result.strikeThroughBorderWidth = style.strikeThroughWidth;
    result.strikeThroughColor = md::ValueBridge::color(style.strikeThroughColor);

    // Underline
    result.underlineBorderWidth = style.underlineWidth;
    result.underlineBottomPaddingFactor = style.underlineBottomPaddingFactor;
    result.underlineColor = md::ValueBridge::color(style.underlineColor);
    return result;
}

@end

@implementation MarklineConfig

+ (MarklineStyle *)snapshot {
    return [MarklineStyle styleWithCoreStyle:md::MLLayoutConfig::Instance().snapshot()];
}


/// table border color
+ (void)setTableBorderColor:(UIColor *)color {
    md::MLLayoutConfig::Instance().setTableBorderColor(md::ValueBridge::color(color));
}

+ (UIColor *)tableBorderColor {
    return md::ValueBridge::color(md::MLLayoutConfig::Instance().getTableBorderColor());
}


/// table border width
+ (void)setTableBorderWidth:(CGFloat)tableBorderWidth {
    md::MLLayoutConfig::Instance().setTableBorderWidth(tableBorderWidth);
}

+ (CGFloat)tableBorderWidth {
    return md::MLLayoutConfig::Instance().getTableBorderWidth();
}

/// table cell insets
+ (void)setTableCellInsets:(UIEdgeInsets)insets {
    std::shared_ptr<md::Insets> temp = std::make_shared<md::Insets>(insets.top, insets.left, insets.bottom, insets.right);
    md::MLLayoutConfig::Instance().setTableCellInsets(temp);
}

+ (UIEdgeInsets)tableCellInsets {
    std::shared_ptr<md::Insets> temp = md::MLLayoutConfig::Instance().getTableCellInsets();
    return UIEdgeInsetsMake(temp->top, temp->left, temp->bottom, temp->right);
}


#pragma mark - Quote

/// quote left rule width
+ (void)setQuoteLeftRuleWidth:(CGFloat)quoteLeftRuleWidth {
    md::MLLayoutConfig::Instance().setQuoteLeftRuleWidth(quoteLeftRuleWidth);
}

+ (CGFloat)quoteLeftRuleWidth {
    return md::MLLayoutConfig::Instance().getQuoteLeftRuleWidth();
}

+ (void)setQuoteLeftRuleBackgroundColor:(UIColor *)quoteLeftRuleBackgroundColor {
    md::MLLayoutConfig::Instance().setQuoteLeftRuleBackgroundColor(md::ValueBridge::color(quoteLeftRuleBackgroundColor));
}

+ (UIColor *)quoteLeftRuleBackgroundColor {
    return md::ValueBridge::color(md::MLLayoutConfig::Instance().getQuoteLeftRuleBackgroundColor());
}

+ (void)setQuoteForegroundColor:(UIColor *)quoteForegroundColor {
    md::MLLayoutConfig::Instance().setQuoteForegroundColor(md::ValueBridge::color(quoteForegroundColor));
}

+ (UIColor *)quoteForegroundColor {
    return md::ValueBridge::color(md::MLLayoutConfig::Instance().getQuoteForegroundColor());
}

+ (void)setQuoteContentInsets:(UIEdgeInsets)insets {
    std::shared_ptr<md::Insets> temp = std::make_shared<md::Insets>(insets.top, insets.left, insets.bottom, insets.right);
    md::MLLayoutConfig::Instance().setQuoteContentInsets(temp);
}

+ (UIEdgeInsets)quoteContentInsets {
    std::shared_ptr<md::Insets> temp = md::MLLayoutConfig::Instance().getQuoteContentInsets();
    return UIEdgeInsetsMake(temp->top, temp->left, temp->bottom, temp->right);
}

#pragma mark - Link

+ (void)setLinkForegroundColor:(UIColor *)linkForegroundColor {
    md::MLLayoutConfig::Instance().setLinkForegroundColor(md::ValueBridge::color(linkForegroundColor));
}

+ (UIColor *)linkForegroundColor {
    return md::ValueBridge::color(md::MLLayoutConfig::Instance().getLinkForegroundColor());
}

#pragma mark - Code(``)

+ (void)setCodeBackgroundColor:(UIColor *)codeBackgroundColor {
    md::MLLayoutConfig::Instance().setCodeBackgroundColor(md::ValueBridge::color(codeBackgroundColor));
}

+ (UIColor *)codeBackgroundColor {
    return md::ValueBridge::color(md::MLLayoutConfig::Instance().getCodeBackgroundColor());
}

+ (void)setCodeContentInsets:(UIEdgeInsets)insets {
    std::shared_ptr<md::Insets> temp = std::make_shared<md::Insets>(insets.top, insets.left, insets.bottom, insets.right);
    md::MLLayoutConfig::Instance().setCodeContentInsets(temp);
}

+ (UIEdgeInsets)codeContentInsets {
    std::shared_ptr<md::Insets> temp = md::MLLayoutConfig::Instance().getCodeContentInsets();
    return UIEdgeInsetsMake(temp->top, temp->left, temp->bottom, temp->right);
}

+ (void)setShowsCodeBlockLineNumbers:(BOOL)showsCodeBlockLineNumbers {
    md::MLLayoutConfig::Instance().setShowsCodeBlockLineNumbers(showsCodeBlockLineNumbers);
}

+ (BOOL)showsCodeBlockLineNumbers {
    return md::MLLayoutConfig::Instance().getShowsCodeBlockLineNumbers();
}


#pragma mark - List

+ (void)setListLeftPadding:(CGFloat)listLeftPadding {
    md::MLLayoutConfig::Instance().setListLeftPadding(listLeftPadding);
}

+ (CGFloat)listLeftPadding {
    return md::MLLayoutConfig::Instance().getListLeftPadding();
}

#pragma mark - setListLeftPadding

+ (void)setStrikeThroughBorderWidth:(CGFloat)strikeThroughBorderWidth {
    md::MLLayoutConfig::Instance().setStrikeThroughBorderWidth(strikeThroughBorderWidth);
}

+ (CGFloat)strikeThroughBorderWidth {
    return md::MLLayoutConfig::Instance().getStrikeThroughBorderWidth();
}

+ (void)setStrikeThroughColor:(UIColor *)strikeThroughColor {
    md::MLLayoutConfig::Instance().setStrikeThroughColor(md::ValueBridge::color(strikeThroughColor));
}

+ (UIColor *)strikeThroughColor {
    return md::ValueBridge::color(md::MLLayoutConfig::Instance().getStrikeThroughColor());
}

#pragma mark - Underline

+ (void)setUnderlineBorderWidth:(CGFloat)underlineBorderWidth {
    md::MLLayoutConfig::Instance().setUnderlineBorderWidth(underlineBorderWidth);
}

+ (CGFloat)underlineBorderWidth {
    return md::MLLayoutConfig::Instance().getUnderlineBorderWidth();
}

+ (void)setUnderlineBottomPaddingFactor:(CGFloat)underlineBottomPaddingFactor {
    md::MLLayoutConfig::Instance().setUnderlineBottomPaddingFactor(underlineBottomPaddingFactor);
}

+ (CGFloat)underlineBottomPaddingFactor {
    return md::MLLayoutConfig::Instance().getUnderlineBottomPaddingFactor();
}

+ (void)setUnderlineColor:(UIColor *)underlineColor {
    md::MLLayoutConfig::Instance().setUnderlineColor(md::ValueBridge::color(underlineColor));
}

+ (UIColor *)underlineColor {
    return md::ValueBridge::color(md::MLLayoutConfig::Instance().getUnderlineColor());
}

@end
