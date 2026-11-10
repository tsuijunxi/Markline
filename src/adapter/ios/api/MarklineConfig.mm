//
//  MarklineConfig.mm
//  Markline
//
//  Created by tsuijunxi on 2026/6/15.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MarklineConfig.h"
#import "MLLayoutConfig.h"
#import "MLValueBridge.h"
#import "Insets.h"
#import "MarklineEngineInternal.h"

@implementation MarklineStyle

- (instancetype)init {
    if ((self = [super init])) {
        _tableBorderWidth = 1.0;
        _tableBorderColor = [UIColor colorWithRed:0xdf / 255.0 green:0xe2 / 255.0 blue:0xe5 / 255.0 alpha:1.0];
        _tableCellInsets = UIEdgeInsetsMake(5, 8, 5, 8);
        _quoteLeftRuleWidth = 4.0;
        _quoteLeftRuleBackgroundColor = [UIColor colorWithRed:0xdf / 255.0 green:0xe2 / 255.0 blue:0xe5 / 255.0 alpha:1.0];
        _quoteContentInsets = UIEdgeInsetsMake(4, 8, 4, 0);
        _quoteForegroundColor = [UIColor colorWithRed:0x99 / 255.0 green:0x99 / 255.0 blue:0x99 / 255.0 alpha:1.0];
        _linkForegroundColor = [UIColor colorWithRed:0x3f / 255.0 green:0x5c / 255.0 blue:0xd4 / 255.0 alpha:1.0];
        _codeBackgroundColor = [UIColor colorWithRed:0xdf / 255.0 green:0xe2 / 255.0 blue:0xe5 / 255.0 alpha:1.0];
        _codeContentInsets = UIEdgeInsetsMake(0, 0, 0, 0);
        _showsCodeBlockLineNumbers = YES;
        _listLeftPadding = 0.0;
        _strikeThroughBorderWidth = 1.0;
        _strikeThroughColor = [UIColor colorWithRed:0x00 / 255.0 green:0x00 / 255.0 blue:0x00 / 255.0 alpha:1.0];
        _underlineBorderWidth = 1.0;
        _underlineBottomPaddingFactor = 1.0;
        _underlineColor = [UIColor colorWithRed:0x00 / 255.0 green:0x00 / 255.0 blue:0x00 / 255.0 alpha:1.0];
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    MarklineStyle *copy = [[[self class] allocWithZone:zone] init];
    copy.tableBorderWidth = self.tableBorderWidth;
    copy.tableBorderColor = self.tableBorderColor;
    copy.tableCellInsets = self.tableCellInsets;
    copy.quoteLeftRuleWidth = self.quoteLeftRuleWidth;
    copy.quoteLeftRuleBackgroundColor = self.quoteLeftRuleBackgroundColor;
    copy.quoteContentInsets = self.quoteContentInsets;
    copy.quoteForegroundColor = self.quoteForegroundColor;
    copy.linkForegroundColor = self.linkForegroundColor;
    copy.codeBackgroundColor = self.codeBackgroundColor;
    copy.codeContentInsets = self.codeContentInsets;
    copy.showsCodeBlockLineNumbers = self.showsCodeBlockLineNumbers;
    copy.showsCodeBlockLanguage = self.showsCodeBlockLanguage;
    copy.showsCodeBlockCopyButton = self.showsCodeBlockCopyButton;
    copy.wrapsCodeBlockLines = self.wrapsCodeBlockLines;
    copy.listLeftPadding = self.listLeftPadding;
    copy.strikeThroughBorderWidth = self.strikeThroughBorderWidth;
    copy.strikeThroughColor = self.strikeThroughColor;
    copy.underlineBorderWidth = self.underlineBorderWidth;
    copy.underlineBottomPaddingFactor = self.underlineBottomPaddingFactor;
    copy.underlineColor = self.underlineColor;
    return copy;
}

- (md::MarkdownLayoutStyle)coreStyle {
    md::MarkdownLayoutStyle style;
    style.tableBorderWidth = self.tableBorderWidth;
    style.tableBorderColor = md::MLValueBridge::color(self.tableBorderColor);
    style.tableCellInsets = {self.tableCellInsets.top, self.tableCellInsets.left, self.tableCellInsets.bottom, self.tableCellInsets.right};
    style.quoteRuleWidth = self.quoteLeftRuleWidth;
    style.quoteRuleColor = md::MLValueBridge::color(self.quoteLeftRuleBackgroundColor);
    style.quoteContentInsets = {self.quoteContentInsets.top, self.quoteContentInsets.left, self.quoteContentInsets.bottom, self.quoteContentInsets.right};
    style.quoteForegroundColor = md::MLValueBridge::color(self.quoteForegroundColor);
    style.linkForegroundColor = md::MLValueBridge::color(self.linkForegroundColor);
    style.codeBackgroundColor = md::MLValueBridge::color(self.codeBackgroundColor);
    style.codeContentInsets = {self.codeContentInsets.top, self.codeContentInsets.left, self.codeContentInsets.bottom, self.codeContentInsets.right};
    style.showsCodeBlockLineNumbers = self.showsCodeBlockLineNumbers;
    style.showsCodeBlockLanguage = self.showsCodeBlockLanguage;
    style.showsCodeBlockCopyButton = self.showsCodeBlockCopyButton;
    style.wrapsCodeBlockLines = self.wrapsCodeBlockLines;
    style.listLeftPadding = self.listLeftPadding;
    style.strikeThroughWidth = self.strikeThroughBorderWidth;
    style.strikeThroughColor = md::MLValueBridge::color(self.strikeThroughColor);
    style.underlineWidth = self.underlineBorderWidth;
    style.underlineBottomPaddingFactor = self.underlineBottomPaddingFactor;
    style.underlineColor = md::MLValueBridge::color(self.underlineColor);
    return style;
}

+ (instancetype)styleWithCoreStyle:(const md::MarkdownLayoutStyle&)style {
    MarklineStyle *result = [[self alloc] init];
    result.tableBorderWidth = style.tableBorderWidth;
    result.tableBorderColor = md::MLValueBridge::color(style.tableBorderColor);
    result.tableCellInsets = UIEdgeInsetsMake(style.tableCellInsets.top, style.tableCellInsets.left, style.tableCellInsets.bottom, style.tableCellInsets.right);
    result.quoteLeftRuleWidth = style.quoteRuleWidth;
    result.quoteLeftRuleBackgroundColor = md::MLValueBridge::color(style.quoteRuleColor);
    result.quoteContentInsets = UIEdgeInsetsMake(style.quoteContentInsets.top, style.quoteContentInsets.left, style.quoteContentInsets.bottom, style.quoteContentInsets.right);
    result.quoteForegroundColor = md::MLValueBridge::color(style.quoteForegroundColor);
    result.linkForegroundColor = md::MLValueBridge::color(style.linkForegroundColor);
    result.codeBackgroundColor = md::MLValueBridge::color(style.codeBackgroundColor);
    result.codeContentInsets = UIEdgeInsetsMake(style.codeContentInsets.top, style.codeContentInsets.left, style.codeContentInsets.bottom, style.codeContentInsets.right);
    result.showsCodeBlockLineNumbers = style.showsCodeBlockLineNumbers;
    result.showsCodeBlockLanguage = style.showsCodeBlockLanguage;
    result.showsCodeBlockCopyButton = style.showsCodeBlockCopyButton;
    result.wrapsCodeBlockLines = style.wrapsCodeBlockLines;
    result.listLeftPadding = style.listLeftPadding;
    result.strikeThroughBorderWidth = style.strikeThroughWidth;
    result.strikeThroughColor = md::MLValueBridge::color(style.strikeThroughColor);
    result.underlineBorderWidth = style.underlineWidth;
    result.underlineBottomPaddingFactor = style.underlineBottomPaddingFactor;
    result.underlineColor = md::MLValueBridge::color(style.underlineColor);
    return result;
}

@end

@implementation MarklineConfig

+ (MarklineStyle *)snapshot {
    return [MarklineStyle styleWithCoreStyle:md::MLLayoutConfig::Instance().snapshot()];
}


/// table border color
+ (void)setTableBorderColor:(UIColor *)color {
    md::MLLayoutConfig::Instance().setTableBorderColor(md::MLValueBridge::color(color));
}

+ (UIColor *)tableBorderColor {
    return md::MLValueBridge::color(md::MLLayoutConfig::Instance().getTableBorderColor());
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
    md::MLLayoutConfig::Instance().setQuoteLeftRuleBackgroundColor(md::MLValueBridge::color(quoteLeftRuleBackgroundColor));
}

+ (UIColor *)quoteLeftRuleBackgroundColor {
    return md::MLValueBridge::color(md::MLLayoutConfig::Instance().getQuoteLeftRuleBackgroundColor());
}

+ (void)setQuoteForegroundColor:(UIColor *)quoteForegroundColor {
    md::MLLayoutConfig::Instance().setQuoteForegroundColor(md::MLValueBridge::color(quoteForegroundColor));
}

+ (UIColor *)quoteForegroundColor {
    return md::MLValueBridge::color(md::MLLayoutConfig::Instance().getQuoteForegroundColor());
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
    md::MLLayoutConfig::Instance().setLinkForegroundColor(md::MLValueBridge::color(linkForegroundColor));
}

+ (UIColor *)linkForegroundColor {
    return md::MLValueBridge::color(md::MLLayoutConfig::Instance().getLinkForegroundColor());
}

#pragma mark - Code(``)

+ (void)setCodeBackgroundColor:(UIColor *)codeBackgroundColor {
    md::MLLayoutConfig::Instance().setCodeBackgroundColor(md::MLValueBridge::color(codeBackgroundColor));
}

+ (UIColor *)codeBackgroundColor {
    return md::MLValueBridge::color(md::MLLayoutConfig::Instance().getCodeBackgroundColor());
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
    md::MLLayoutConfig::Instance().setStrikeThroughColor(md::MLValueBridge::color(strikeThroughColor));
}

+ (UIColor *)strikeThroughColor {
    return md::MLValueBridge::color(md::MLLayoutConfig::Instance().getStrikeThroughColor());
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
    md::MLLayoutConfig::Instance().setUnderlineColor(md::MLValueBridge::color(underlineColor));
}

+ (UIColor *)underlineColor {
    return md::MLValueBridge::color(md::MLLayoutConfig::Instance().getUnderlineColor());
}

@end
