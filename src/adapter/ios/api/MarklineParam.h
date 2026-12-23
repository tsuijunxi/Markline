//
//  MarklineParam.h
//  Markline
//
//  Created by tsuijunxi on 18/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "ImageDownloaderDelegate.h"
#import <UIKit/UIKit.h>
#import "MarklineTypes.h"
#import "MarklineCustomContent.h"
// Preserve existing clients that obtained document results through this header.
#import "MarklineDocument.h"

NS_ASSUME_NONNULL_BEGIN

@class MarklineStyle;

/// Mutable build input. Copy before changing configuration used by an in-flight request.
@interface MarklineParam : NSObject <NSCopying>

/// Nil inherits global defaults; builds retain their own resolved style snapshot.
@property (nonatomic, copy, nullable) MarklineStyle *layoutStyle;

/// Original Markdown source; defaults to an empty string.
@property (nonatomic, copy) NSString *content;

/// Enables formula delimiters ($...$, $$...$$, \(...\), \[...\]); defaults to NO.
/// Formula bodies currently use text fallback; this does not enable mathematical typesetting.
@property (nonatomic, assign) BOOL enableMath;

/// Available layout width in points; set before building. Defaults to the minimum width of 1.
@property (nonatomic, assign) CGFloat maxWidth;

/// Font family requested by the paragraph; defaults to System, with fallback for missing characters.
@property (nonatomic, copy) NSString *fontName;

/// Base text size in points; defaults to 16. Non-finite/out-of-range values are normalized.
@property (nonatomic, assign) CGFloat fontSize;

/// the style only affect the text and the default  value is MarklineFontStyleRegular (optional)
@property (nonatomic, assign) MarklineFontStyle fontStyle;

/// Additional line-height ratio: requested line height is fontSize * (1 + lineSpace). Defaults to 0.35.
@property (nonatomic, assign) CGFloat lineSpace;

/// Paragraph alignment. Natural follows the paragraph base direction; justified expansion is limited.
@property (nonatomic, assign) MarklineAlign align;

/// the foreground color,  default is [UIColor blackColor] (optional)
@property (nonatomic, strong) UIColor *foregroundColor;

/// the background color,  default is [UIColor whiteColor] (optional)
@property (nonatomic, strong) UIColor *backgroundColor;

/// Optional custom-node factory. Called on the build thread, which may be a worker thread.
@property (nonatomic, copy, nullable) CustomViewParamGenerateFunc generatefunc;

/// Custom HTML tags that may be passed to generatefunc. Tags are matched case-insensitively.
@property (nonatomic, copy) NSArray<NSString *> *allowedCustomHTMLTags;

/// Nil until an image downloader is registered with MarklineEngine.
@property (nonatomic, strong, class, nullable) id<ImageDownloaderDelegate> imageDownloaderDelegate;

/// Uses a right-to-left base direction and corresponding container defaults; mixed text still uses Bidi.
@property (nonatomic, assign) BOOL enableSemanticContentRightToLeft;

@end

NS_ASSUME_NONNULL_END
