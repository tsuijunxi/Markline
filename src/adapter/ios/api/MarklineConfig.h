//
//  MarklineConfig.h
//  Markline
//
//  Created by tsuijunxi on 2026/6/15.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MarklineEngine.h"

NS_ASSUME_NONNULL_BEGIN


/// Dimensions below use logical points. For request-local changes, prefer MarklineParam.layoutStyle.

/// Per-document block styles. Copy before changing a style used by another request.
/// New instances use library defaults; +[MarklineConfig snapshot] captures global defaults.
@interface MarklineStyle : NSObject <NSCopying>

#pragma mark - Table

/// Table body fill as packed 0xAARRGGBB; table text inherits the document foreground.
@property (nonatomic, assign) uint32_t tableBackgroundColor;

/// Table header fill as packed 0xAARRGGBB.
@property (nonatomic, assign) uint32_t tableHeaderBackgroundColor;

/// Table cell border thickness in points.
@property (nonatomic, assign) CGFloat tableBorderWidth;

/// Table cell border color.
@property (nonatomic, strong, nullable) UIColor *tableBorderColor;

/// Padding inside each table cell, in points.
@property (nonatomic, assign) UIEdgeInsets tableCellInsets;

#pragma mark - Quote

/// Quote rule thickness, deducted from the child layout width.
@property (nonatomic, assign) CGFloat quoteLeftRuleWidth;

/// Quote rule color.
@property (nonatomic, strong, nullable) UIColor *quoteLeftRuleBackgroundColor;

/// Padding between the quote rule/container and its children, in points.
@property (nonatomic, assign) UIEdgeInsets quoteContentInsets;

/// Inherited text color inside quoted content.
@property (nonatomic, strong, nullable) UIColor *quoteForegroundColor;

#pragma mark - Link

/// Text color for links.
@property (nonatomic, strong, nullable) UIColor *linkForegroundColor;

#pragma mark - Code Appearance

/// Background color for inline code and code blocks.
@property (nonatomic, strong, nullable) UIColor *codeBackgroundColor;

/// Code content padding in points; included in measurement.
@property (nonatomic, assign) UIEdgeInsets codeContentInsets;

#pragma mark - Code Block Layout and Controls

/// Whether code blocks reserve and display a fixed line-number column.
@property (nonatomic, assign) BOOL showsCodeBlockLineNumbers;

/// Whether code blocks show the language label in a measured header.
@property (nonatomic, assign) BOOL showsCodeBlockLanguage;

/// Whether code blocks show a whole-code copy button in the header.
@property (nonatomic, assign) BOOL showsCodeBlockCopyButton;

/// Defaults to NO. Display wrapping does not change code text or logical line numbers.
@property (nonatomic, assign) BOOL wrapsCodeBlockLines;

/// Line-number text as packed 0xAARRGGBB; used only when line numbers are shown.
@property (nonatomic, assign) uint32_t codeLineNumberColor;

#pragma mark - Code Syntax Colors

// Syntax colors below apply to code-block tokens and use packed 0xAARRGGBB values.
// Resolve theme-dependent colors in the host before building.

/// Plain code text and tokens without a specialized syntax color.
@property (nonatomic, assign) uint32_t codePlainColor;

/// Keywords such as if, return and class.
@property (nonatomic, assign) uint32_t codeKeywordColor;

/// String literals.
@property (nonatomic, assign) uint32_t codeStringColor;

/// Comments.
@property (nonatomic, assign) uint32_t codeCommentColor;

/// Numeric literals.
@property (nonatomic, assign) uint32_t codeNumberColor;

/// Operators.
@property (nonatomic, assign) uint32_t codeOperatorColor;

/// Type names.
@property (nonatomic, assign) uint32_t codeTypeColor;

/// Function names.
@property (nonatomic, assign) uint32_t codeFunctionColor;

/// Property and member names.
@property (nonatomic, assign) uint32_t codePropertyColor;

/// Preprocessor directives.
@property (nonatomic, assign) uint32_t codePreprocessorColor;

#pragma mark - List

/// Additional gap between a list marker and its content, in points.
@property (nonatomic, assign) CGFloat listLeftPadding;

#pragma mark - Strikethrough

/// Strikethrough thickness in points.
@property (nonatomic, assign) CGFloat strikeThroughBorderWidth;

/// Strikethrough color.
@property (nonatomic, strong, nullable) UIColor *strikeThroughColor;

#pragma mark - Underline

/// Underline thickness in points.
@property (nonatomic, assign) CGFloat underlineBorderWidth;

/// Multiplier controlling underline offset below the text baseline.
@property (nonatomic, assign) CGFloat underlineBottomPaddingFactor;

/// Underline color.
@property (nonatomic, strong, nullable) UIColor *underlineColor;

@end

/// Global defaults captured by new builds; existing documents retain their resolved style.
@interface MarklineConfig : NSObject

/// Returns an independent copy of the current global defaults.
+ (MarklineStyle *)snapshot;

#pragma mark - Table

/// Application default: Table cell border thickness in points.
@property (nonatomic, assign, class) CGFloat tableBorderWidth;

/// Application default: Table cell border color.
@property (nonatomic, strong, class) UIColor *tableBorderColor;

/// Application default: Padding inside each table cell, in points.
@property (nonatomic, assign, class) UIEdgeInsets tableCellInsets;


#pragma mark - Quote

/// Application default: Quote rule thickness, deducted from the child layout width.
@property (nonatomic, assign, class) CGFloat quoteLeftRuleWidth;

/// Application default: Quote rule color.
@property (nonatomic, strong, class) UIColor *quoteLeftRuleBackgroundColor;

/// Application default: Padding between the quote rule/container and its children, in points.
@property (nonatomic, assign, class) UIEdgeInsets quoteContentInsets;

/// Application default: Inherited text color inside quoted content.
@property (nonatomic, strong, class) UIColor *quoteForegroundColor;


#pragma mark - Link

/// Application default: Text color for links.
@property (nonatomic, strong, class) UIColor *linkForegroundColor;


#pragma mark - Code(``)

/// Application default: Background color for inline code and code blocks.
@property (nonatomic, strong, class) UIColor *codeBackgroundColor;

/// Application default: Code content padding in points; included in measurement.
@property (nonatomic, assign, class) UIEdgeInsets codeContentInsets;

/// Application default: Whether code blocks reserve and display a fixed line-number column.
@property (nonatomic, assign, class) BOOL showsCodeBlockLineNumbers;


#pragma mark - List

/// Application default: Additional gap between a list marker and its content, in points.
@property (nonatomic, assign, class) CGFloat listLeftPadding;


#pragma mark - StrikeThrough

/// Application default: Strikethrough thickness in points.
@property (nonatomic, assign, class) CGFloat strikeThroughBorderWidth;

/// Application default: Strikethrough color.
@property (nonatomic, strong, class) UIColor *strikeThroughColor;


#pragma mark - Underline

/// Application default: Underline thickness in points.
@property (nonatomic, assign, class) CGFloat underlineBorderWidth;

/// Application default: Multiplier controlling underline offset below the text baseline.
@property (nonatomic, assign, class) CGFloat underlineBottomPaddingFactor;

/// Application default: Underline color.
@property (nonatomic, strong, class) UIColor *underlineColor;


@end

NS_ASSUME_NONNULL_END
