//
//  MarklineEngine.h
//  Markline
//
//  Created by tsuijunxi on 2023/6/15.
//

#import "MarklineEngine.h"

NS_ASSUME_NONNULL_BEGIN


/***
/// This is the default layout config
 
// table
[MarklineConfig setTableBorderWidth:1.5];
[MarklineConfig setTableCellInsets:UIEdgeInsetsMake(10, 10, 10, 10)];
[MarklineConfig setTableBorderColor:UIRGBColorMake(223, 226, 229)];

// quote
[MarklineConfig setQuoteLeftRuleWidth:5];
[MarklineConfig setQuoteContentInsets:UIEdgeInsetsMake(10, 20, 10, 0.f)];
[MarklineConfig setQuoteLeftRuleBackgroundColor:UIRGBColorMake(223, 226, 229)];
[MarklineConfig setQuoteForegroundColor:UIRGBColorMake(153, 153, 153)];

// code
[MarklineConfig setCodeContentInsets:UIEdgeInsetsMake(4.f, 6.f, 4.f, 6.f)];
[MarklineConfig setCodeBackgroundColor:UIRGBColorMake(223, 226, 229)];

// link
[MarklineConfig setLinkForegroundColor:UIRGBColorMake(63, 92, 212)];

// list
[MarklineConfig setListLeftPadding:10.f];

// underline
[MarklineConfig setUnderlineColor:[UIColor blackColor]];
[MarklineConfig setUnderlineBottomPaddingFactor:1.f];
[MarklineConfig setUnderlineBorderWidth:1.f];

// strikethrough
[MarklineConfig setStrikeThroughColor:[UIColor blackColor]];
[MarklineConfig setStrikeThroughBorderWidth:1.f];
**/

/// Per-document block styles. Copy before changing a style used by another request.
/// New instances use library defaults; +[MarklineConfig snapshot] captures global defaults.
@interface MarklineStyle : NSObject <NSCopying>
@property (nonatomic, assign) CGFloat tableBorderWidth;
@property (nonatomic, strong, nullable) UIColor *tableBorderColor;
@property (nonatomic, assign) UIEdgeInsets tableCellInsets;
@property (nonatomic, assign) CGFloat quoteLeftRuleWidth;
@property (nonatomic, strong, nullable) UIColor *quoteLeftRuleBackgroundColor;
@property (nonatomic, assign) UIEdgeInsets quoteContentInsets;
@property (nonatomic, strong, nullable) UIColor *quoteForegroundColor;
@property (nonatomic, strong, nullable) UIColor *linkForegroundColor;
@property (nonatomic, strong, nullable) UIColor *codeBackgroundColor;
@property (nonatomic, assign) UIEdgeInsets codeContentInsets;
@property (nonatomic, assign) BOOL showsCodeBlockLineNumbers;
@property (nonatomic, assign) BOOL showsCodeBlockLanguage;
@property (nonatomic, assign) BOOL showsCodeBlockCopyButton;
/// Defaults to NO. Display wrapping does not change code text or logical line numbers.
@property (nonatomic, assign) BOOL wrapsCodeBlockLines;
@property (nonatomic, assign) CGFloat listLeftPadding;
@property (nonatomic, assign) CGFloat strikeThroughBorderWidth;
@property (nonatomic, strong, nullable) UIColor *strikeThroughColor;
@property (nonatomic, assign) CGFloat underlineBorderWidth;
@property (nonatomic, assign) CGFloat underlineBottomPaddingFactor;
@property (nonatomic, strong, nullable) UIColor *underlineColor;
@end

@interface MarklineConfig : NSObject

+ (MarklineStyle *)snapshot;

#pragma mark - Table

@property (nonatomic, assign, class) CGFloat tableBorderWidth;

@property (nonatomic, strong, class) UIColor *tableBorderColor;

@property (nonatomic, assign, class) UIEdgeInsets tableCellInsets;


#pragma mark - Quote

@property (nonatomic, assign, class) CGFloat quoteLeftRuleWidth;

@property (nonatomic, strong, class) UIColor *quoteLeftRuleBackgroundColor;

@property (nonatomic, assign, class) UIEdgeInsets quoteContentInsets;

@property (nonatomic, strong, class) UIColor *quoteForegroundColor;


#pragma mark - Link

@property (nonatomic, strong, class) UIColor *linkForegroundColor;


#pragma mark - Code(``)

@property (nonatomic, strong, class) UIColor *codeBackgroundColor;

@property (nonatomic, assign, class) UIEdgeInsets codeContentInsets;

@property (nonatomic, assign, class) BOOL showsCodeBlockLineNumbers;


#pragma mark - List

@property (nonatomic, assign, class) CGFloat listLeftPadding;


#pragma mark - StrikeThrough

@property (nonatomic, assign, class) CGFloat strikeThroughBorderWidth;

@property (nonatomic, strong, class) UIColor *strikeThroughColor;


#pragma mark - Underline

@property (nonatomic, assign, class) CGFloat underlineBorderWidth;

@property (nonatomic, assign, class) CGFloat underlineBottomPaddingFactor;

@property (nonatomic, strong, class) UIColor *underlineColor;


@end

NS_ASSUME_NONNULL_END
