#include <stdexcept>
#include "Color_iOS.h"
#include "Graphics2D_iOS.h"
#import "MarklineCustomElementInternal.h"
#include "ValueBridge.h"
#include "View_iOS.h"

@implementation MarklineCustomElementRequest
- (instancetype)initWithCoreRequest:(const md::CustomElementRequest &)input {
    if ((self = [super init])) {
        _kind = static_cast<MarklineCustomElementKind>(input.key.kind);
        _structure = static_cast<MarklineCustomElementStructure>(input.structure);
        _tag = md::ValueBridge::string(input.key.tag);
        _attributes = [md::ValueBridge::dictionary(input.attributes) copy];
        _body = md::ValueBridge::string(input.body);
        _identifier = md::ValueBridge::string(input.stableNodeId);
        _sourceRange = input.sourceRange.isValid()
                           ? NSMakeRange(input.sourceRange.start, input.sourceRange.end - input.sourceRange.start)
                           : NSMakeRange(NSNotFound, 0);
        _displayMath = input.displayMath;
    }
    return self;
}
@end

@implementation MarklineCustomElementContext {
    std::function<double(double)> _measure;
    NSThread *_owner;
}
- (instancetype)initWithCoreContext:(const md::CustomElementLayoutContext &)input {
    if ((self = [super init])) {
        _minimumSize = CGSizeMake(input.constraints.minWidth, input.constraints.minHeight);
        _maximumSize = CGSizeMake(input.constraints.maxWidth, input.constraints.maxHeight);
        _fontName = md::ValueBridge::string(input.fontName);
        _fontSize = input.fontSize;
        _fontStyle = static_cast<MarklineFontStyle>(input.fontStyle);
        _rasterScale = input.rasterScale;
        if (const auto color = std::dynamic_pointer_cast<md::Color_iOS>(input.foreground))
            _foregroundColor = [UIColor colorWithCGColor:color->_color];
        if (const auto color = std::dynamic_pointer_cast<md::Color_iOS>(input.background))
            _backgroundColor = [UIColor colorWithCGColor:color->_color];
        _measure = input.measureMarkdown;
        _owner = NSThread.currentThread;
    }
    return self;
}
- (CGSize)measureMarkdownWithWidth:(CGFloat)width {
    if (!_measure || _owner != NSThread.currentThread)
        [NSException raise:NSInternalInconsistencyException
                    format:@"CustomElement Markdown measurement is unavailable or expired"];
    return CGSizeMake(width, _measure(width));
}
- (void)expire {
    _measure = {};
    _owner = nil;
}
@end

@implementation MarklineCustomElementDeclaration
- (instancetype)initHandled:(BOOL)handled identifier:(NSString *)identifier source:(NSString *)source {
    if ((self = [super init])) {
        _handled = handled;
        _markdownIdentifier = [identifier copy];
        _markdownSource = [source copy];
    }
    return self;
}
+ (instancetype)handled {
    return [[self alloc] initHandled:YES identifier:@"" source:@""];
}
+ (instancetype)notHandled {
    return [[self alloc] initHandled:NO identifier:@"" source:@""];
}
- (instancetype)initWithMarkdownIdentifier:(NSString *)identifier source:(NSString *)source {
    if (!identifier.length || !source)
        [NSException raise:NSInvalidArgumentException format:@"CustomElement requires a Markdown identity and source"];
    return [self initHandled:YES identifier:identifier source:source];
}
@end

/// Keeps the Markdown body owned, painted and hit-tested by the engine.
@interface MLPreparedElementChrome : UIView
@property(nonatomic) CGRect markdownRect;
@property(nonatomic, strong) UIView *chrome;
@end
@implementation MLPreparedElementChrome
- (void)layoutSubviews {
    [super layoutSubviews];
    self.chrome.frame = self.bounds;
    UIBezierPath *path = [UIBezierPath bezierPathWithRect:self.bounds];
    [path appendPath:[UIBezierPath bezierPathWithRect:self.markdownRect]];
    CAShapeLayer *mask = [CAShapeLayer layer];
    mask.path = path.CGPath;
    mask.fillRule = kCAFillRuleEvenOdd;
    self.layer.mask = mask;
}
- (UIView *)hitTest:(CGPoint)point withEvent:(UIEvent *)event {
    return CGRectContainsPoint(self.markdownRect, point) ? nil : [super hitTest:point withEvent:event];
}
@end

namespace {
class ImageProduct final : public md::CustomElementDrawable {
   public:
    explicit ImageProduct(CGImageRef image) : image_(CGImageRetain(image)) {}
    ~ImageProduct() override { CGImageRelease(image_); }
    size_t memoryCost() const override { return CGImageGetBytesPerRow(image_) * CGImageGetHeight(image_); }
    bool paint(md::Graphics2D &graphics, double x, double y, double width, double height) const override {
        auto *ios = dynamic_cast<md::Graphics2D_iOS *>(&graphics);
        CGContextRef context = ios ? ios->nativeContext() : nullptr;
        if (!context) return false;
        CGContextSaveGState(context);
        CGContextTranslateCTM(context, x, y + height);
        CGContextScaleCTM(context, 1, -1);
        CGContextDrawImage(context, CGRectMake(0, 0, width, height), image_);
        CGContextRestoreGState(context);
        return true;
    }

   private:
    CGImageRef image_;
};
}  // namespace

@implementation MarklinePreparedCustomElement {
    MarklineCustomElementViewFactory _factory;
    std::shared_ptr<const md::CustomElementDrawable> _drawing;
}
- (instancetype)initProduct {
    return [super init];
}
- (instancetype)initWithWidth:(CGFloat)width
                       height:(CGFloat)height
                        depth:(CGFloat)depth
                 markdownRect:(CGRect)rect
            accessibilityText:(NSString *)text
                      factory:(MarklineCustomElementViewFactory)factory {
    if (!factory) [NSException raise:NSInvalidArgumentException format:@"CustomElement requires a view factory"];
    if ((self = [super init])) {
        _width = width;
        _height = height;
        _depth = depth;
        _markdownRect = rect;
        _accessibilityText = [text copy];
        _factory = [factory copy];
    }
    return self;
}
- (instancetype)initWithImage:(CGImageRef)image
                        width:(CGFloat)width
                       height:(CGFloat)height
                        depth:(CGFloat)depth
            accessibilityText:(NSString *)text {
    if (!image) [NSException raise:NSInvalidArgumentException format:@"CustomElement requires an image"];
    if ((self = [super init])) {
        _width = width;
        _height = height;
        _depth = depth;
        _accessibilityText = [text copy];
        _drawing = std::make_shared<ImageProduct>(image);
    }
    return self;
}
- (instancetype)pending {
    MarklinePreparedCustomElement *copy = [self withRevision:_revision];
    copy->_status = MarklineCustomElementStatusPending;
    return copy;
}
- (instancetype)withRevision:(uint64_t)revision {
    // Copy the product so a previously returned publication remains immutable.
    MarklinePreparedCustomElement *copy = [[MarklinePreparedCustomElement alloc] initProduct];
    copy->_width = _width;
    copy->_height = _height;
    copy->_depth = _depth;
    copy->_markdownRect = _markdownRect;
    copy->_accessibilityText = _accessibilityText;
    copy->_drawing = _drawing;
    copy->_factory = _factory;
    copy->_status = _status;
    copy->_revision = revision;
    return copy;
}
- (std::shared_ptr<const md::PreparedCustomElement>)coreElement {
    auto result = std::make_shared<md::PreparedCustomElement>();
    result->size = {_width, _height, _depth};
    result->accessibilityText = md::ValueBridge::utf8(_accessibilityText);
    result->markdownRect = {_markdownRect.origin.x, _markdownRect.origin.y, _markdownRect.size.width,
                            _markdownRect.size.height};
    if (_drawing) {
        result->presentation = md::CustomElementPresentation::Drawable;
        result->drawable = _drawing;
    } else {
        // The publication pins the immutable factory product. The formula
        // index is weak and never owns the product or the mounted UIView.
        const CGRect rect = _markdownRect;
        const CGSize preparedSize = CGSizeMake(_width, _height + _depth);
        ViewRenderBlock create = ^UIView *(NSDictionary *, double width, double height, double depth) {
            UIView *view = self->_factory(preparedSize, rect);
            if (CGRectIsEmpty(rect)) return view;
            MLPreparedElementChrome *host =
                [[MLPreparedElementChrome alloc] initWithFrame:CGRectMake(0, 0, width, height + depth)];
            host.markdownRect = rect;
            host.chrome = view;
            [host addSubview:view];
            return host;
        };
        result->hostedView = std::make_shared<md::View_iOS>(_width, _height, _depth, create, @{});
    }
    return result;
}
@end

@implementation MLViewportFormulaProvider
@end

@implementation MarklineCustomElementProvider
- (instancetype)initWithPrepare:(MarklineCustomElementPrepare)prepare {
    return [self initWithDeclaration:nil prepare:prepare concurrent:NO];
}
- (instancetype)initWithDeclaration:(MarklineCustomElementDeclare)declaration
                            prepare:(MarklineCustomElementPrepare)prepare
                         concurrent:(BOOL)concurrent {
    if (!prepare) [NSException raise:NSInvalidArgumentException format:@"CustomElement requires prepare"];
    if ((self = [super init])) {
        _declaration = [declaration copy];
        _prepare = [prepare copy];
        _concurrent = concurrent;
    }
    return self;
}
@end

@implementation MarklineCustomElementRegistration
- (instancetype)initWithKind:(MarklineCustomElementKind)kind
                         tag:(NSString *)tag
                   structure:(MarklineCustomElementStructure)structure
                    provider:(MarklineCustomElementProvider *)provider {
    if (!provider || (kind == MarklineCustomElementKindTag && !tag.length))
        [NSException raise:NSInvalidArgumentException format:@"Invalid CustomElement registration"];
    if ((self = [super init])) {
        _kind = kind;
        _tag = [tag copy];
        _structure = structure;
        _provider = provider;
    }
    return self;
}
+ (instancetype)tag:(NSString *)tag
          structure:(MarklineCustomElementStructure)structure
           provider:(MarklineCustomElementProvider *)provider {
    return [[self alloc] initWithKind:MarklineCustomElementKindTag tag:tag structure:structure provider:provider];
}
+ (instancetype)image:(MarklineCustomElementProvider *)provider {
    return [[self alloc] initWithKind:MarklineCustomElementKindImage
                                  tag:@""
                            structure:MarklineCustomElementStructureInline
                             provider:provider];
}
+ (instancetype)cachedImageWithPrepare:(MarklineCustomElementPrepare)prepare {
    if (!prepare) [NSException raise:NSInvalidArgumentException format:@"Cached image requires prepare"];
    NSCache<NSArray *, MarklinePreparedCustomElement *> *cache = [NSCache new];
    cache.countLimit = 32;
    // Keep only the immutable ObjC product. coreElement still creates a
    // publication-local View_iOS wrapper, and each host owns its own UIView.
    MarklineCustomElementProvider *provider = [[MarklineCustomElementProvider alloc]
        initWithPrepare:^MarklinePreparedCustomElement *(MarklineCustomElementRequest *request,
                                                         MarklineCustomElementContext *context) {
            NSArray *key = @[
                request.identifier, [NSValue valueWithRange:request.sourceRange], request.attributes, request.body,
                [NSValue valueWithCGSize:context.minimumSize], [NSValue valueWithCGSize:context.maximumSize],
                context.fontName, @(context.fontSize), @(context.fontStyle), @(context.rasterScale),
                context.foregroundColor ?: NSNull.null, context.backgroundColor ?: NSNull.null
            ];
            MarklinePreparedCustomElement *product = [cache objectForKey:key];
            if (product) return product;
            product = prepare(request, context);
            if (product && product.status == MarklineCustomElementStatusReady) [cache setObject:product forKey:key];
            return product;
        }];
    return [self image:provider];
}
+ (instancetype)cachedLatexWithPrepare:(MarklineCustomElementPrepare)prepare {
    if (!prepare) [NSException raise:NSInvalidArgumentException format:@"Cached formula requires prepare"];
    NSMapTable<NSArray *, MarklinePreparedCustomElement *> *live = [NSMapTable strongToWeakObjectsMapTable];
    // The default provider gate serializes access. Never retain the expiring context.
    return [self latex:[[MLViewportFormulaProvider alloc]
        initWithPrepare:^MarklinePreparedCustomElement *(MarklineCustomElementRequest *request,
                                                         MarklineCustomElementContext *context) {
            if (request.sourceRange.location == NSNotFound) return prepare(request, context);
            NSArray *key = @[
                request.identifier, [NSValue valueWithRange:request.sourceRange], request.attributes, request.body,
                @(request.displayMath), [NSValue valueWithCGSize:context.minimumSize],
                [NSValue valueWithCGSize:context.maximumSize], context.fontName, @(context.fontSize),
                @(context.fontStyle), @(context.rasterScale), context.foregroundColor ?: NSNull.null,
                context.backgroundColor ?: NSNull.null
            ];
            MarklinePreparedCustomElement *product = [live objectForKey:key];
            if (product) return product;
            product = prepare(request, context);
            if (product && product.status == MarklineCustomElementStatusReady)
                [live setObject:product forKey:key];
            return product;
        }]];
}
+ (instancetype)latex:(MarklineCustomElementProvider *)provider {
    return [[self alloc] initWithKind:MarklineCustomElementKindLaTeX
                                  tag:@""
                            structure:MarklineCustomElementStructureInline
                             provider:provider];
}
@end
