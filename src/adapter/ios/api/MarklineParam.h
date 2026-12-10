//
//  MarklineParam.h
//  Markline
//
//  Created by tsuijunxi on 18/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "ImageDownloaderDelegate.h"
#import <UIKit/UIKit.h>

/// Main-thread native view factory. Dimensions are points; height + depth is the total height.
typedef UIView *_Nonnull(^CustomViewRender)(NSDictionary * _Nonnull attr, double width, double height, double depth);

@class MarklineCustomViewMeasureContext;

/// Constraint-aware build-thread measurement; height/depth are baseline-relative points.
/// Deterministic results may be cached for identical inputs. Separate builds may invoke it concurrently.
/// No UIKit view access is allowed.
typedef void (^CustomViewMeasure)(NSDictionary * _Nonnull attr, MarklineCustomViewMeasureContext * _Nonnull context,
                                double * _Nonnull width, double * _Nonnull height, double * _Nonnull depth);

/// Legacy fixed-size callback. Prefer measureFunc for width-dependent content.
typedef void (^CustomViewLayout)(NSDictionary * _Nonnull attr, double * _Nonnull width, double * _Nonnull height, double * _Nonnull depth);

/// Paired measurement and native-view callbacks for one custom HTML attachment.
@interface CustomViewParam : NSObject

/// Creates the native attachment on the main thread; total height is height + depth.
@property (nonatomic, copy, nonnull) CustomViewRender renderFunc;

/// Reports width and space above/below the baseline on the build thread; do not create UIKit views here.
@property (nonatomic, copy, nullable) CustomViewLayout layoutFunc;

/// Takes precedence over layoutFunc. Supply at least one of these measurement callbacks.
@property (nonatomic, copy, nullable) CustomViewMeasure measureFunc;
@end

/// Build-thread factory for an allowed tag name and its attributes; nil declines the custom attachment.
typedef CustomViewParam *_Nullable(^CustomViewParamGenerateFunc)(NSString *_Nonnull, NSDictionary<NSString *, NSString *> *_Nonnull);

/// Base font traits; bold and italic may be combined.
typedef NS_ENUM(NSInteger, MarklineFontStyle) {
    MarklineFontStyleRegular       = 0,
    MarklineFontStyleBold          = 1 << 1,
    MarklineFontStyleItalic        = 1 << 2,
    MarklineFontStyleBoldItalic    = MarklineFontStyleBold | MarklineFontStyleItalic
};

/// Immutable input to a synchronous custom-content measurement, in logical points.
/// A non-positive maximum dimension means unconstrained.
@interface MarklineCustomViewMeasureContext : NSObject
@property (nonatomic, readonly) CGSize minimumSize;
@property (nonatomic, readonly) CGSize maximumSize;
@property (nonatomic, copy, readonly, nonnull) NSString *fontName;
@property (nonatomic, readonly) double fontSize;
@property (nonatomic, readonly) MarklineFontStyle fontStyle;
- (nonnull instancetype)initWithMinimumSize:(CGSize)minimumSize maximumSize:(CGSize)maximumSize
                                  fontName:(nonnull NSString *)fontName fontSize:(double)fontSize fontStyle:(MarklineFontStyle)fontStyle;
@end

/// Paragraph alignment; natural follows base direction. Justified expansion is currently limited.
typedef NS_ENUM(NSInteger, MarklineAlign) {
    MarklineAlignNatural         = 0,
    MarklineAlignLeft            = 1,
    MarklineAlignRight           = 2,
    MarklineAlignCenter          = 3,
    MarklineAlignJustified       = 4
};

NS_ASSUME_NONNULL_BEGIN

@class MarklineParam;
@class MarklineStyle;
@class MarklineSelectionSnapshot;

/// Immutable preview description computed from a single laid-out document.
@interface MarklineSummary : NSObject

/// Visible preview text, with attachment-aware truncation.
@property (nonatomic, copy, readonly) NSString *text;

/// Height of the preview content in logical points; excludes the host's expand button.
@property (nonatomic, assign, readonly) CGFloat contentHeight;

/// Number of visual layout bands included in the preview, not source newline count.
@property (nonatomic, assign, readonly) NSUInteger lineCount;

/// YES when additional laid-out content lies beyond the preview.
@property (nonatomic, assign, readonly, getter=isTruncated) BOOL truncated;

- (instancetype)init NS_UNAVAILABLE;

@end

/// Visible heading and navigation anchor from a single document publication.
@interface MarklineHeading : NSObject

/// Identifier for lookup within this document; use descriptors from the current publication.
@property (nonatomic, copy, readonly) NSString *identifier;

/// Visible heading text, without Markdown delimiters.
@property (nonatomic, copy, readonly) NSString *title;

/// Markdown heading level, from 1 through 6.
@property (nonatomic, assign, readonly) NSInteger level;

/// Heading bounds in document-local logical points.
@property (nonatomic, assign, readonly) CGRect rect;

/// Content source range in UTF-8 bytes, excluding some Markdown delimiters; not NSString indices.
@property (nonatomic, assign, readonly) NSInteger sourceStart;

/// Exclusive UTF-8 byte end of the heading content range.
@property (nonatomic, assign, readonly) NSInteger sourceEnd;

- (instancetype)init NS_UNAVAILABLE;

@end

/// Code body and language used for whole-block copy, independent of horizontal scrolling.
@interface MarklineCodeBlock : NSObject

/// Identifier for lookup within this document; use descriptors from the current publication.
@property (nonatomic, copy, readonly) NSString *identifier;

/// Code fence language label; empty when no language was supplied.
@property (nonatomic, copy, readonly) NSString *language;

/// Parsed code body without fences or line numbers; MD4C may normalize tabs and line endings.
@property (nonatomic, copy, readonly) NSString *content;

- (instancetype)init NS_UNAVAILABLE;

@end

/// Published layout and query results. Retain while displaying or querying; UIKit mounting stays on main.
@interface MarklineDocument : NSObject

/// Laid-out document width in logical points.
@property (nonatomic, assign, readonly) CGFloat width;

/// Full laid-out document height in logical points, before preview or playback clipping.
@property (nonatomic, assign, readonly) CGFloat height;

/// Published visible text without Markdown delimiters; excludes a streaming suffix held back from display.
@property (nonatomic, copy, readonly) NSString *rawContent;

/// Code block descriptors from this publication; obtain a new list after replacing the document.
@property (nonatomic, copy, readonly) NSArray<MarklineCodeBlock *> *codeBlocks;

/// Visible headings in document order, with anchors and geometry from this publication.
@property (nonatomic, copy, readonly) NSArray<MarklineHeading *> *headings;

/// Literal rendered-text search; does not change selection. At most 10,000 results.
- (NSArray<MarklineSelectionSnapshot *> *)findText:(NSString *)query caseSensitive:(BOOL)caseSensitive limit:(NSUInteger)limit;

/// Computes a layout-based preview; zero leaves the document untruncated. Does not alter publication.
- (MarklineSummary *)summaryWithLineLimit:(NSUInteger)lineLimit;

/// Optional worker-thread preparation of the immutable playback index; no parsing or relayout.
- (BOOL)preparePlayback;

/// A copy of the captured build parameters, with global style defaults resolved.
@property (nonatomic, copy, readonly, nullable) MarklineParam *param;

@end


/// Mutable build input. Copy before changing configuration used by an in-flight request.
@interface MarklineParam : NSObject <NSCopying>

/// Nil inherits global defaults; builds retain their own resolved style snapshot.
@property (nonatomic, copy, nullable) MarklineStyle *layoutStyle;

/// Original Markdown source; defaults to an empty string.
@property (nonatomic, copy) NSString *content;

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
