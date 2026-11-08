//
//  MarklineParam.h
//  Markline
//
//  Created by tsuijunxi on 18/3/2026.
//

#import "ImageDownloaderDelegate.h"
#import <UIKit/UIKit.h>

typedef UIView *_Nonnull(^CustomViewRender)(NSDictionary * _Nonnull attr, double width, double height, double depth);
typedef void (^CustomViewLayout)(NSDictionary * _Nonnull attr, double * _Nonnull width, double * _Nonnull height, double * _Nonnull depth);

@interface CustomViewParam : NSObject
@property (nonatomic, copy, nonnull) CustomViewRender renderFunc;
@property (nonatomic, copy, nonnull) CustomViewLayout layoutFunc;
@end

typedef CustomViewParam *_Nullable(^CustomViewParamGenerateFunc)(NSString *_Nonnull, NSDictionary<NSString *, NSString *> *_Nonnull);

typedef NS_ENUM(NSInteger, MarklineFontStyle) {
    MarklineFontStyleRegular       = 0,
    MarklineFontStyleBold          = 1 << 1,
    MarklineFontStyleItalic        = 1 << 2,
    MarklineFontStyleBoldItalic    = MarklineFontStyleBold | MarklineFontStyleItalic
};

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

@interface MarklineSummary : NSObject

@property (nonatomic, copy, readonly) NSString *text;
@property (nonatomic, assign, readonly) CGFloat contentHeight;
@property (nonatomic, assign, readonly) NSUInteger lineCount;
@property (nonatomic, assign, readonly, getter=isTruncated) BOOL truncated;

- (instancetype)init NS_UNAVAILABLE;

@end

@interface MarklineHeading : NSObject

@property (nonatomic, copy, readonly) NSString *identifier;
@property (nonatomic, copy, readonly) NSString *title;
@property (nonatomic, assign, readonly) NSInteger level;
@property (nonatomic, assign, readonly) CGRect rect;
/// Content source range in UTF-8 bytes, excluding some Markdown delimiters; not NSString indices.
@property (nonatomic, assign, readonly) NSInteger sourceStart;
@property (nonatomic, assign, readonly) NSInteger sourceEnd;

- (instancetype)init NS_UNAVAILABLE;

@end

@interface MarklineCodeBlock : NSObject

@property (nonatomic, copy, readonly) NSString *identifier;
@property (nonatomic, copy, readonly) NSString *language;
@property (nonatomic, copy, readonly) NSString *content;

- (instancetype)init NS_UNAVAILABLE;

@end

@interface MarklineDocument : NSObject

@property (nonatomic, assign, readonly) CGFloat width;
@property (nonatomic, assign, readonly) CGFloat height;
@property (nonatomic, copy, readonly) NSString *rawContent;
@property (nonatomic, copy, readonly) NSArray<MarklineCodeBlock *> *codeBlocks;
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


@interface MarklineParam : NSObject <NSCopying>

/// Nil inherits global defaults; builds retain their own resolved style snapshot.
@property (nonatomic, copy, nullable) MarklineStyle *layoutStyle;

/// the markdown content (required)
@property (nonatomic, copy) NSString *content;

/// the max width of view (required)
@property (nonatomic, assign) CGFloat maxWidth;

/// font name (optional)
@property (nonatomic, copy) NSString *fontName;

/// font size (required)
@property (nonatomic, assign) CGFloat fontSize;

/// the style only affect the text and the default  value is MarklineFontStyleRegular (optional)
@property (nonatomic, assign) MarklineFontStyle fontStyle;

/// linespace (optional)
@property (nonatomic, assign) CGFloat lineSpace;

/// alignment (optional)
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

/// support RTL
@property (nonatomic, assign) BOOL enableSemanticContentRightToLeft;

@end

NS_ASSUME_NONNULL_END
