#pragma once

#import <UIKit/UIKit.h>
#import "MarklineTypes.h"

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, MarklineCustomElementKind) {
    MarklineCustomElementKindTag,
    MarklineCustomElementKindImage,
    MarklineCustomElementKindLaTeX
};

typedef NS_ENUM(NSInteger, MarklineCustomElementStructure) {
    MarklineCustomElementStructureInline,
    MarklineCustomElementStructureBlock,
    MarklineCustomElementStructureMarkdownContainer
};

typedef NS_ENUM(NSInteger, MarklineCustomElementStatus) {
    MarklineCustomElementStatusReady,
    MarklineCustomElementStatusPending,
    MarklineCustomElementStatusUnsupported,
    MarklineCustomElementStatusFailed,
    MarklineCustomElementStatusCancelled
};

/// Owned input snapshot. Body contains the original formula or opaque tag body.
/// Source offsets address UTF-8 bytes in the owning Markdown region.
@interface MarklineCustomElementRequest : NSObject

@property(nonatomic, readonly) MarklineCustomElementKind kind;
@property(nonatomic, readonly) MarklineCustomElementStructure structure;
@property(nonatomic, copy, readonly) NSString *tag;
@property(nonatomic, copy, readonly) NSDictionary<NSString *, NSString *> *attributes;
@property(nonatomic, copy, readonly) NSString *body;
@property(nonatomic, copy, readonly) NSString *identifier;
@property(nonatomic, readonly) NSRange sourceRange;
@property(nonatomic, readonly) BOOL displayMath;

- (instancetype)init NS_UNAVAILABLE;

@end

/// Build-thread access to constraints and the resolved appearance. Never create
/// UIKit views here. Markdown measurement expires when prepare returns.
@interface MarklineCustomElementContext : NSObject

@property(nonatomic, readonly) CGSize minimumSize;
@property(nonatomic, readonly) CGSize maximumSize;
@property(nonatomic, copy, readonly) NSString *fontName;
@property(nonatomic, readonly) double fontSize;
@property(nonatomic, readonly) MarklineFontStyle fontStyle;
@property(nonatomic, readonly) CGFloat rasterScale;
@property(nonatomic, strong, readonly, nullable) UIColor *foregroundColor;
@property(nonatomic, strong, readonly, nullable) UIColor *backgroundColor;

/// Only available for MarkdownContainer; width is in logical points.
- (CGSize)measureMarkdownWithWidth:(CGFloat)width;

- (instancetype)init NS_UNAVAILABLE;

@end

/// Only an explicit notHandled declaration delegates to the built-in provider.
/// Containers declare one engine-owned Markdown body before it is parsed.
@interface MarklineCustomElementDeclaration : NSObject

@property(nonatomic, readonly) BOOL handled;
@property(nonatomic, copy, readonly) NSString *markdownIdentifier;
@property(nonatomic, copy, readonly) NSString *markdownSource;

+ (instancetype)handled;
+ (instancetype)notHandled;
- (instancetype)initWithMarkdownIdentifier:(NSString *)identifier source:(NSString *)source;

- (instancetype)init NS_UNAVAILABLE;

@end

/// Main-thread creation only. Dimensions and the Markdown rectangle have already
/// been chosen during prepare; the factory must not measure again.
typedef UIView *_Nonnull (^MarklineCustomElementViewFactory)(CGSize size, CGRect markdownRect);

/// Immutable product. Height and depth reserve space above/below the baseline.
/// CGImage is retained and drawn directly on Markline's canvas. A view factory is
/// retained lazily; Views are reused within one host and never reparented between hosts.
@interface MarklinePreparedCustomElement : NSObject

@property(nonatomic, readonly) CGFloat width;
@property(nonatomic, readonly) CGFloat height;
@property(nonatomic, readonly) CGFloat depth;
@property(nonatomic, readonly) CGRect markdownRect;
@property(nonatomic, copy, readonly) NSString *accessibilityText;
@property(nonatomic, readonly) MarklineCustomElementStatus status;
@property(nonatomic, readonly) uint64_t revision;

- (instancetype)initWithWidth:(CGFloat)width
                       height:(CGFloat)height
                        depth:(CGFloat)depth
                 markdownRect:(CGRect)markdownRect
            accessibilityText:(NSString *)text
                      factory:(MarklineCustomElementViewFactory)factory;

- (instancetype)initWithImage:(CGImageRef)image
                        width:(CGFloat)width
                       height:(CGFloat)height
                        depth:(CGFloat)depth
            accessibilityText:(NSString *)text;

/// Pending products must still have valid dimensions and a drawable/view factory.
- (instancetype)pending;

/// Change the version when the prepared content changes without new geometry.
- (instancetype)withRevision:(uint64_t)revision;

- (instancetype)init NS_UNAVAILABLE;

@end

typedef MarklineCustomElementDeclaration *_Nonnull (^MarklineCustomElementDeclare)(
    MarklineCustomElementRequest *request);
/// Returning nil is a preparation failure, never delegation to another provider.
typedef MarklinePreparedCustomElement *_Nullable (^MarklineCustomElementPrepare)(MarklineCustomElementRequest *request,
                                                                                 MarklineCustomElementContext *context);

/// Blocks run on the build thread, serialized by default, including nested body
/// measurement. Set concurrent only when the provider and its captures are safe.
@interface MarklineCustomElementProvider : NSObject

@property(nonatomic, copy, readonly, nullable) MarklineCustomElementDeclare declaration;
@property(nonatomic, copy, readonly) MarklineCustomElementPrepare prepare;
@property(nonatomic, readonly) BOOL concurrent;

- (instancetype)initWithPrepare:(MarklineCustomElementPrepare)prepare;
- (instancetype)initWithDeclaration:(nullable MarklineCustomElementDeclare)declaration
                            prepare:(MarklineCustomElementPrepare)prepare
                         concurrent:(BOOL)concurrent;

- (instancetype)init NS_UNAVAILABLE;

@end

/// A build captures these immutable bindings. Business registrations override a
/// built-in of the same kind; changing bindings requires a new build/session.
@interface MarklineCustomElementRegistration : NSObject

@property(nonatomic, readonly) MarklineCustomElementKind kind;
@property(nonatomic, copy, readonly) NSString *tag;
@property(nonatomic, readonly) MarklineCustomElementStructure structure;
@property(nonatomic, strong, readonly) MarklineCustomElementProvider *provider;

+ (instancetype)tag:(NSString *)tag
          structure:(MarklineCustomElementStructure)structure
           provider:(MarklineCustomElementProvider *)provider;
+ (instancetype)image:(MarklineCustomElementProvider *)provider;
/// Opt in only for pure image preparation. Scope this registration to one
/// stream. Identical inputs may share a ready product, never a mounted UIView.
/// Pending and failed results are retried. Recreate the registration when
/// external inputs (for example the host theme) change.
+ (instancetype)cachedImageWithPrepare:(MarklineCustomElementPrepare)prepare NS_SWIFT_NAME(cachedImage(prepare:));
+ (instancetype)latex:(MarklineCustomElementProvider *)provider;
/// Per-stream reuse for deterministic hosted formulas. Only live, ready
/// products are indexed. Factories must create a fresh view for each host.
/// On the main canvas, mounting can be deferred until a formula nears the viewport.
/// Replace the registration if preparation depends on changed external state.
+ (instancetype)cachedLatexWithPrepare:(MarklineCustomElementPrepare)prepare NS_SWIFT_NAME(cachedLatex(prepare:));

- (instancetype)init NS_UNAVAILABLE;

@end

NS_ASSUME_NONNULL_END
