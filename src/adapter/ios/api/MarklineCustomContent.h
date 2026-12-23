//
//  MarklineCustomContent.h
//  Markline
//
//  Created by tsuijunxi on 12/13/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

// Public callbacks and parameters for custom attachments and business-owned Markdown regions.
#pragma once

#import <UIKit/UIKit.h>
#import "MarklineTypes.h"

@class MarklineCustomViewMeasureContext;
@class CustomViewParam;
@class MarklineMarkdownContent;
@class MarklineCustomContainerLayout;
@class MarklineCustomContainerLayoutContext;

/// Constraint-aware build-thread measurement; height/depth are baseline-relative points.
/// Deterministic results may be cached for identical inputs. Separate builds may invoke it concurrently.
/// No UIKit view access is allowed.
typedef void (^CustomViewMeasure)(NSDictionary * _Nonnull attr, MarklineCustomViewMeasureContext * _Nonnull context, double * _Nonnull width, double * _Nonnull height, double * _Nonnull depth);

/// Legacy fixed-size callback. Prefer measureFunc for width-dependent content.
typedef void (^CustomViewLayout)(NSDictionary * _Nonnull attr, double * _Nonnull width, double * _Nonnull height, double * _Nonnull depth);

/// Main-thread native view factory. Dimensions are points; height + depth is the total height.
typedef UIView *_Nonnull(^CustomViewRender)(NSDictionary * _Nonnull attr, double width, double height, double depth);

/// Build-thread factory for an allowed tag name and its attributes; nil declines the custom attachment.
typedef CustomViewParam *_Nullable(^CustomViewParamGenerateFunc)(NSString *_Nonnull, NSDictionary<NSString *, NSString *> *_Nonnull);

/// Build-thread content declaration. The body is opaque business HTML; return the engine-owned region.
typedef MarklineMarkdownContent *_Nonnull(^MarklineContainerContentBlock)(NSDictionary *_Nonnull attributes, NSString *_Nonnull body);

/// Build-thread layout callback. Measure the region, then return its rectangle and total card height.
typedef MarklineCustomContainerLayout *_Nonnull(^MarklineContainerLayoutBlock)(NSDictionary *_Nonnull attributes, MarklineCustomContainerLayoutContext *_Nonnull context);

/// Main-thread chrome factory. Native views must leave the Markdown rectangle to the engine.
typedef UIView *_Nonnull(^MarklineContainerRenderBlock)(NSDictionary *_Nonnull attributes, double width, double height, CGRect markdownRect);

/// Paired measurement and native-view callbacks for one custom HTML attachment.
@interface CustomViewParam : NSObject

/// Creates the native attachment on the main thread; total height is height + depth.
@property (nonatomic, copy, nonnull) CustomViewRender renderFunc;

/// Reports width and space above/below the baseline on the build thread; do not create UIKit views here.
@property (nonatomic, copy, nullable) CustomViewLayout layoutFunc;

/// Takes precedence over layoutFunc. Supply at least one of these measurement callbacks.
@property (nonatomic, copy, nullable) CustomViewMeasure measureFunc;
@end

/// A business-supplied Markdown source, identified within its owning card.
@interface MarklineMarkdownContent : NSObject

@property (nonatomic, copy, readonly, nonnull) NSString *identifier;

@property (nonatomic, copy, readonly, nonnull) NSString *source;

- (nonnull instancetype)initWithIdentifier:(nonnull NSString *)identifier source:(nonnull NSString *)source;

@end

/// Build-thread measurement access. Valid only during the layout callback; never retain it.
@interface MarklineCustomContainerLayoutContext : NSObject

@property (nonatomic, readonly) CGFloat maximumWidth;

- (CGSize)measureMarkdownWithWidth:(CGFloat)width;

- (nonnull instancetype)init NS_UNAVAILABLE;

@end

/// The business positions its measured Markdown body and supplies the total card height.
@interface MarklineCustomContainerLayout : NSObject

@property (nonatomic, readonly) CGRect markdownRect;

@property (nonatomic, readonly) CGFloat height;

- (nonnull instancetype)initWithMarkdownRect:(CGRect)rect height:(CGFloat)height;

@end

/// Business owns the opaque HTML body, extracts <markdown> itself and declares one content region.
/// Content/layout run on the build thread; render runs on main. The region remains in the same
/// document and native chrome is clipped out of its rectangle, including for hit testing.
@interface CustomContainerParam : CustomViewParam

@property (nonatomic, copy, readonly, nonnull) MarklineContainerContentBlock content;

@property (nonatomic, copy, readonly, nonnull) MarklineContainerLayoutBlock containerLayout;

@property (nonatomic, copy, readonly, nonnull) MarklineContainerRenderBlock containerRender;

- (nonnull instancetype)initWithContent:(nonnull MarklineContainerContentBlock)content
                                layout:(nonnull MarklineContainerLayoutBlock)layout
                                render:(nonnull MarklineContainerRenderBlock)render;

- (nonnull instancetype)init NS_UNAVAILABLE;

@end

/// Immutable input to a synchronous custom-content measurement, in logical points.
/// A non-positive maximum dimension means unconstrained.
@interface MarklineCustomViewMeasureContext : NSObject

@property (nonatomic, readonly) CGSize minimumSize;

@property (nonatomic, readonly) CGSize maximumSize;

@property (nonatomic, copy, readonly, nonnull) NSString *fontName;

@property (nonatomic, readonly) double fontSize;

@property (nonatomic, readonly) MarklineFontStyle fontStyle;

- (nonnull instancetype)initWithMinimumSize:(CGSize)minimumSize maximumSize:(CGSize)maximumSize fontName:(nonnull NSString *)fontName fontSize:(double)fontSize fontStyle:(MarklineFontStyle)fontStyle;

@end
