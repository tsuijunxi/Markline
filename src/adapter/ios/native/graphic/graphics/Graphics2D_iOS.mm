//
//  Graphics2D_iOS.mm
//  Markline
//
//  Created by tsuijunxi on 19/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "Graphics2D_iOS.h"
#import "MarklineView.h"
#include "View_iOS.h"
#include "Font_iOS.h"
#include "ImageView_iOS.h"
#include "CustomElementRasterImage.h"
#import <ImageIO/ImageIO.h>
#include "RenderPlanPainter.h"

#include <algorithm>
#include <limits>
#include <utility>


@interface MarklineView (FormulaViewport)
- (CGRect)marklineFormulaViewport;
@end

namespace md {
#if MARKLINE_STREAM_PROFILING_ENABLED
namespace diagnostics {
namespace {
__weak UIView* samplePaintHost;
void (^samplePaintObserver)(bool, double);
}
void setSamplePaintObserver(UIView* host, void (^observer)(bool, double)) {
    NSCAssert(NSThread.isMainThread, @"Paint observation is main-thread only");
    if (!observer && samplePaintHost != host) return;
    samplePaintHost = observer ? host : nil;
    samplePaintObserver = [observer copy];
}
class SamplePaintScope final {
public:
    explicit SamplePaintScope(UIView* view) {
        if (!NSThread.isMainThread || !samplePaintHost || !view || ![view isDescendantOfView:samplePaintHost]) return;
        observer_ = samplePaintObserver; mainHost_ = view == samplePaintHost;
        if (observer_) start_ = std::chrono::steady_clock::now();
    }
    ~SamplePaintScope() {
        if (observer_) observer_(mainHost_, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start_).count());
    }
private:
    void (^observer_)(bool, double) = nil;
    bool mainHost_ = false;
    std::chrono::steady_clock::time_point start_;
};
}
#endif


CGRect Graphics2D_iOS::visibleRect(UIView* view) {
    CGRect visible = view.bounds;
    for (UIView* ancestor = view.superview; ancestor; ancestor = ancestor.superview) {
        if (ancestor.clipsToBounds || ancestor == view.window) visible = CGRectIntersection(visible, [view convertRect:ancestor.bounds fromView:ancestor]);
    }
    return CGRectIsNull(visible) ? CGRectZero : visible;
}

CGRect Graphics2D_iOS::paintViewportRect(UIView* view) {
    CGRect viewport = view.bounds;
    for (UIView* ancestor = view.superview; ancestor; ancestor = ancestor.superview) {
        if ([ancestor isKindOfClass:UIScrollView.class] && ancestor.clipsToBounds) {
            viewport = CGRectIntersection(viewport, [view convertRect:ancestor.bounds fromView:ancestor]);
        }
    }
    return CGRectIsNull(viewport) ? CGRectZero : viewport;
}

// One draw owns its preflight results. Nested draws get a separate scope and
// every exit (including validation failure) releases the borrowed fonts.
struct Graphics2D_iOS::PaintFonts {
    PaintFonts*& active;
    PaintFonts* previous;
    struct Entry {
        ResolvedGlyphFont resolved;
        int size;
    };
    std::vector<Entry> entries;
    size_t last = 0;

    explicit PaintFonts(PaintFonts*& slot) : active(slot), previous(slot) { active = this; }
    ~PaintFonts() {
        active = previous;
        for (const auto& entry : entries) CFRelease(entry.resolved.font);
    }
    PaintFonts(const PaintFonts&) = delete;
    PaintFonts& operator=(const PaintFonts&) = delete;

    CTFontRef lookup(const GlyphRunPaintRequest& request, int size, const GlyphFontCreateResolver& resolve) {
        if (request.fontGeneration != PlatformFontProvider::currentGeneration()) return nullptr;
        auto matches = [&](const Entry& entry) {
            return size == entry.size && request.fontGeneration == entry.resolved.fontGeneration &&
                   request.stableFontId == entry.resolved.stableFontId;
        };
        if (!entries.empty() && matches(entries[last])) return entries[last].resolved.font;
        for (size_t i = 0; i < entries.size(); ++i) {
            if (i != last && matches(entries[i])) {
                last = i;
                return entries[i].resolved.font;
            }
        }
        auto result = resolve(request.stableFontId, size, request.fontGeneration);
        if (!result.font) return nullptr;
        if (result.stableFontId != request.stableFontId || result.fontGeneration != request.fontGeneration) {
            CFRelease(result.font);
            return nullptr;
        }
        last = entries.size();
        entries.push_back({std::move(result), size});
        return entries.back().resolved.font;
    }
};

RenderPlanPaintResult Graphics2D_iOS::paint(const std::shared_ptr<const RenderPlan>& requestedPlan, double originX, double originY, const FrameRect* clip, PaintMode mode) {
    // Custom-view callbacks can replace the host's current plan during painting.
    const std::shared_ptr<const RenderPlan> plan = requestedPlan;
    if (!plan) {
        RenderPlanPaintResult rejected;
        rejected.mode = mode;
        rejected.publishable = false;
        rejected.publicationOutcome = TextPublicationOutcome::Discarded;
        rejected.stableLineFailureReason = "render-plan-unavailable";
        return rejected;
    }
    if (mode == PaintMode::Validate) return RenderPlanPainter(*plan, *this, originX, originY, clip, mode).paint();
    if (!_context || !_color || !_color->_color) {
        RenderPlanPaintResult rejected;
        rejected.totalCommands = plan->commandCount();
        rejected.retainedGlyphFailures = plan->retainedGlyphSummary().commandCount;
        rejected.publishable = false;
        rejected.publicationOutcome = TextPublicationOutcome::Discarded;
        rejected.stableLineFailureReason = "canvas-unavailable";
        return rejected;
    }

#if MARKLINE_STREAM_PROFILING_ENABLED
    const diagnostics::SamplePaintScope samplePaint(parentView);
#endif
    RetainedGlyphPaintOptions options;
    options.currentFontGeneration = plan->retainedGlyphSummary().fontGeneration;
    const GenerationObserverNotification receipt = PlatformFontProvider::lastGenerationNotification();
    options.currentProviderRolloverGeneration = receipt.generation;
    options.currentProviderRolloverSequence = receipt.sequence;
    PaintFonts fonts(paintFonts_);
    setGlyphPainting(PlatformFontProvider::glyphFontResolver(), options);

    beginViewMountTransaction();
    RenderPlanPaintResult preflight = RenderPlanPainter(*plan, *this, originX, originY, clip, PaintMode::Validate).paint();
    if (!preflight.publishable || preflight.retainedGlyphFailures != 0) {
        preflight.publishable = false;
        if (preflight.publicationOutcome == TextPublicationOutcome::Committed) preflight.publicationOutcome = TextPublicationOutcome::Discarded;
        finishViewMountTransaction(false);
        return preflight;
    }

    // UIKit owns the backing store; paint with the already-bound canvas state.
    const auto previousColor = _color;
    const auto previousFont = _font;
    const CGAffineTransform previousTextMatrix = CGContextGetTextMatrix(_context);
    CGContextSaveGState(_context);
    setColor(_color);
    RenderPlanPaintResult painted = RenderPlanPainter(*plan, *this, originX, originY, clip).paint();
    _color = previousColor;
    _font = previousFont;
    CGContextRestoreGState(_context);
    CGContextSetTextMatrix(_context, previousTextMatrix);

    if (painted.paintedCommands() != preflight.paintedCommands() || painted.retainedGlyphFailures != 0) {
        painted.publishable = false;
        if (painted.stableLineFailureReason.empty()) painted.stableLineFailureReason = "paint-preflight-mismatch";
    }
    if (!painted.publishable && painted.publicationOutcome == TextPublicationOutcome::Committed) painted.publicationOutcome = TextPublicationOutcome::Discarded;
    finishViewMountTransaction(painted.publishable);
    return painted;
}

Graphics2D_iOS::Graphics2D_iOS(CGContextRef context, CGFloat scale) : _scale(scale) {
    fontResolver_ = PlatformFontProvider::glyphFontResolver();
    _context = context;
    _font = std::make_shared<Font_iOS>("Serif", Font::PLAIN, 12);
    _color = std::make_shared<Color_iOS>(255, 0, 0);
    _mountedViews = [[NSMutableArray alloc] init];
    _pendingViews = [[NSMutableArray alloc] init];
    _mountedViewFrames = [[NSMutableArray alloc] init];
    _pendingViewFrames = [[NSMutableArray alloc] init];
    if (context) {
        CGContextRetain(context);
        CGContextSetStrokeColorWithColor(context, NULL);
        CGContextSetFillColorWithColor(context, _color->_color);
        CGContextScaleCTM(context, _scale, _scale);
    }
}

Graphics2D_iOS::Graphics2D_iOS(CGContextRef context) : Graphics2D_iOS(context, 1.f) {
}

Graphics2D_iOS::Graphics2D_iOS() : Graphics2D_iOS(NULL, [UIScreen mainScreen].scale) {
}

Graphics2D_iOS::~Graphics2D_iOS() {
    if(_context) CGContextRelease(_context);
}

void Graphics2D_iOS::setContext(CGContextRef context) {
    if (_context == context) return;
    if (_context) CGContextRelease(_context);
    _context = context;
    if (_context) CGContextRetain(_context);
}

void Graphics2D_iOS::setColor(const std::shared_ptr<Color>& color) {
    std::shared_ptr<Color_iOS> nativeColor = std::dynamic_pointer_cast<Color_iOS>(color);
    if (!nativeColor) return;
    _color = std::move(nativeColor);
    if (!_context) return;
    CGContextSetStrokeColorWithColor(_context, _color->_color);
    CGContextSetFillColorWithColor(_context, _color->_color);
}

bool Graphics2D_iOS::clipBounds(FrameRect& bounds) const {
    if (!_context) return false;
    const CGRect clip = CGContextGetClipBoundingBox(_context);
    bounds = {clip.origin.x, clip.origin.y, clip.size.width, clip.size.height};
    return true;
}

void Graphics2D_iOS::setGlyphPainting(GlyphFontCreateResolver resolver, RetainedGlyphPaintOptions options) {
    fontResolver_ = resolver ? std::move(resolver) : PlatformFontProvider::glyphFontResolver();
    glyphOptions_ = options;
}

GlyphPaintResult Graphics2D_iOS::drawGlyphRun(const GlyphRunPaintRequest& request, PaintMode mode) {
    GlyphPaintResult result;
    result.retainedGlyphFailure = true;
    if (!request.valid()) return result;
    if (glyphOptions_.currentFontGeneration != 0 && request.fontGeneration != glyphOptions_.currentFontGeneration) return result;
    if (glyphOptions_.currentProviderRolloverSequence != 0 && (request.providerRolloverSequence != glyphOptions_.currentProviderRolloverSequence || request.providerRolloverGeneration != glyphOptions_.currentProviderRolloverGeneration)) {
        result.providerReceiptMismatch = true;
        result.status = GlyphPaintStatus::Retry;
        return result;
    }
    if (request.containsColorGlyphs && !glyphOptions_.supportsColorGlyphs) return result;
    if (!fontResolver_) return result;

    const GlyphRunPaintContract& contract = *request.run;
    if (!_context && mode == PaintMode::Draw) return result;
    CTFontRef font = nullptr;
    // Standalone validation and custom resolvers keep their original +1 contract.
    struct LocalFont {
        CTFontRef value = nullptr;
        ~LocalFont() { if (value) CFRelease(value); }
    } local;
    if (paintFonts_) {
        font = paintFonts_->lookup(request, contract.textPaint.fontSize, fontResolver_);
    } else {
        auto resolved = fontResolver_(request.stableFontId, contract.textPaint.fontSize, request.fontGeneration);
        local.value = font = resolved.font;
        if (resolved.stableFontId != request.stableFontId || resolved.fontGeneration != request.fontGeneration) return result;
    }
    if (!font) return result;

    // Preflight still checks every ID. Only the draw pass needs CoreText arrays.
    const size_t count = contract.glyphs.size();
    if (mode == PaintMode::Validate) {
        for (const auto& glyph : contract.glyphs) {
            if (glyph.glyphId > std::numeric_limits<CGGlyph>::max()) {
                return result;
            }
        }
    } else {
        // Code tokens and line numbers are usually short. Keep scratch storage
        // local to the call so nested paints never share mutable buffers.
        constexpr size_t inlineCount = 32;
        CGGlyph shortGlyphs[inlineCount];
        CGPoint shortPositions[inlineCount];
        std::unique_ptr<CGGlyph[]> longGlyphs;
        std::unique_ptr<CGPoint[]> longPositions;
        if (count > inlineCount) {
            longGlyphs.reset(new CGGlyph[count]);
            longPositions.reset(new CGPoint[count]);
        }
        CGGlyph* glyphs = longGlyphs ? longGlyphs.get() : shortGlyphs;
        CGPoint* positions = longPositions ? longPositions.get() : shortPositions;
        for (size_t index = 0; index < count; ++index) {
            const auto& glyph = contract.glyphs[index];
            if (glyph.glyphId > std::numeric_limits<CGGlyph>::max()) {
                return result;
            }
            glyphs[index] = static_cast<CGGlyph>(glyph.glyphId);
            positions[index] = CGPointMake(request.originX + glyph.x, request.originY + glyph.y);
        }
        // The text matrix must be restored separately from graphics state.
        const CGAffineTransform previousTextMatrix = CGContextGetTextMatrix(_context);
        CGContextSaveGState(_context);
        const CGFloat baseline = request.originY + contract.baselineY;
        CGAffineTransform textMatrix = CGAffineTransformTranslate(CGAffineTransformIdentity, 0.0, baseline * 2.0);
        textMatrix = CGAffineTransformScale(textMatrix, 1.0, -1.0);
        CGContextSetTextMatrix(_context, textMatrix);
        if (textOpacity_.empty() || !request.participatesInTextFade) {
            CTFontDrawGlyphs(font, glyphs, positions, count, _context);
        } else {
            for (size_t begin = 0; begin < count;) {
                const double alpha = glyphOpacity(textOpacity_, contract.glyphs[begin].sourceRange);
                size_t end = begin + 1;
                while (end < count && glyphOpacity(textOpacity_, contract.glyphs[end].sourceRange) == alpha) ++end;
                CGContextSetAlpha(_context, alpha);
                if (alpha > 0) CTFontDrawGlyphs(font, glyphs + begin, positions + begin, end - begin, _context);
                begin = end;
            }
        }
        CGContextRestoreGState(_context);
        CGContextSetTextMatrix(_context, previousTextMatrix);
    }
    result.status = GlyphPaintStatus::Painted;
    result.retainedGlyphFailure = false;
    return result;
}

std::shared_ptr<Color> Graphics2D_iOS::getColor() {
    return _color;
}

std::shared_ptr<Font> Graphics2D_iOS::getFont() {
    return _font;
}

void Graphics2D_iOS::setFont(const std::shared_ptr<Font>& font) {
    std::shared_ptr<Font_iOS> nativeFont = std::dynamic_pointer_cast<Font_iOS>(font);
    if (nativeFont) _font = std::move(nativeFont);
}

void Graphics2D_iOS::fillRect(double x, double y, double width, double height) {
    if (!_context) return;
    CGContextFillRect(_context, CGRectMake(x, y, width, height));
}

void Graphics2D_iOS::fillRoundedRect(double x, double y, double width, double height, double radiusX, double radiusY) {
    if (!_context) return;
    CGPathRef path = CGPathCreateWithRoundedRect(CGRectMake(x, y, width, height), radiusX, radiusY, nullptr);
    CGContextAddPath(_context, path);
    CGContextFillPath(_context);
    CGPathRelease(path);
}

void Graphics2D_iOS::beginViewMountTransaction() {
    pendingElements_.clear();
    [_pendingViews removeAllObjects];
    [_pendingViewFrames removeAllObjects];
    [_mountedViewFrames removeAllObjects];
    for (UIView *view in _mountedViews) [_mountedViewFrames addObject:[NSValue valueWithCGRect:view.frame]];
}

void Graphics2D_iOS::finishViewMountTransaction(bool publishable) {
    if (!publishable) {
        pendingElements_.clear();
        for (NSUInteger index = 0; index < _mountedViews.count; ++index) _mountedViews[index].frame = _mountedViewFrames[index].CGRectValue;
        [_pendingViews removeAllObjects];
        [_pendingViewFrames removeAllObjects];
        [_mountedViewFrames removeAllObjects];
        return;
    }
    for (UIView *view in _mountedViews) {
        if (![_pendingViews containsObject:view]) [view removeFromSuperview];
    }
    for (NSUInteger index = 0; index < _pendingViews.count; ++index) {
        UIView *view = _pendingViews[index];
        view.frame = _pendingViewFrames[index].CGRectValue;
        if (view.superview != parentView) {
            [view removeFromSuperview];
            [parentView addSubview:view];
        }
        if ([view isKindOfClass:ImageView_iOS.class]) {
            // A sibling paint surface can mount images after the host layout pass.
            // Commit button geometry before accessibility queries the mounted image.
            [view layoutIfNeeded];
            [(ImageView_iOS *)view prepareForDisplay];
        }
        [parentView bringSubviewToFront:view];
    }
    mountedElements_=std::move(pendingElements_);
    [_mountedViews setArray:_pendingViews];
    [_mountedViewFrames removeAllObjects];
    [_pendingViewFrames removeAllObjects];
}


bool Graphics2D_iOS::draw(const GraphicsTextPaint& paint) {
    if (!_context || !_font || !_font->nativeFont()) return false;
    NSString *utf8String = [NSString stringWithCString:paint.text.c_str() encoding:NSUTF8StringEncoding];
    if (!utf8String) return false;
    NSMutableAttributedString *attributedString = [[NSMutableAttributedString alloc] initWithString:utf8String];
    const NSRange fullRange = NSMakeRange(0, attributedString.length);
    [attributedString addAttribute:(__bridge NSString *)kCTFontAttributeName value:(__bridge id)_font->nativeFont() range:fullRange];
    if (_color && _color->_color) {
        [attributedString addAttribute:(__bridge NSString *)kCTForegroundColorAttributeName value:(__bridge id)_color->_color range:fullRange];
    }
    for (const TextSpan& span : paint.spans) {
        if (!span.hasForegroundColor || span.endUtf16 <= span.startUtf16) continue;
        const NSUInteger start = span.startUtf16;
        const NSUInteger end = span.endUtf16;
        if (start >= attributedString.length) continue;
        const NSRange range = NSMakeRange(start, std::min<NSUInteger>(end - start, attributedString.length - start));
        CGColorRef color = createColor(span.foregroundRGBA);
        [attributedString addAttribute:(__bridge NSString *)kCTForegroundColorAttributeName value:(__bridge id)color range:range];
        CGColorRelease(color);
    }
    if (paint.clipped) {
        CGContextSaveGState(_context);
        CGContextClipToRect(_context, CGRectMake(paint.clipX, paint.clipY, paint.clipWidth, paint.clipHeight));
    }
    CTLineRef line = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)attributedString);
    CGContextSaveGState(_context);
    CGContextSetTextPosition(_context, paint.x, paint.baseline);
    CTLineDraw(line, _context);
    CGContextRestoreGState(_context);
    CFRelease(line);
    if (paint.clipped) CGContextRestoreGState(_context);
    return true;
}

CGColorRef Graphics2D_iOS::createColor(uint32_t rgba) {
    const CGFloat components[] = {static_cast<CGFloat>((rgba >> 16) & 0xff) / 255.0, static_cast<CGFloat>((rgba >> 8) & 0xff) / 255.0,
        static_cast<CGFloat>(rgba & 0xff) / 255.0, static_cast<CGFloat>((rgba >> 24) & 0xff) / 255.0};
    CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
    CGColorRef color = CGColorCreate(colorSpace, components);
    CGColorSpaceRelease(colorSpace);
    return color;
}


bool Graphics2D_iOS::draw(const std::shared_ptr<View>& view) {
    if (!view) return false;
    std::shared_ptr<View> mounted=view;
    auto element=std::dynamic_pointer_cast<View_iOS>(view);
    if(element) {
        // A dirty rectangle may cover only a few glyphs. Cull against the
        // full paint surface, never the current CGContext damage clip.
        UIView *host = parentView;
        if ([host isKindOfClass:MarklineView.class] && host.window &&
            element->deferFormulaMount([(MarklineView *)host marklineFormulaViewport])) return true;
        UIView* existing=element->mountedView();
        if(existing.superview && existing.superview!=parentView) {
            element=element->copyForMount();mounted=element;
        }
        if(element->hasReuseIdentity() && !element->mountedView()) {
            for(const auto& previous:mountedElements_) {
                UIView* candidate=previous->mountedView();
                if(candidate.superview==parentView && ![_pendingViews containsObject:candidate] && element->canReuse(*previous)) {
                    element->adoptMountedView(*previous);break;
                }
            }
        }
    }
    UIView *nativeView = (__bridge UIView *)mounted->getNativeView();
    if(element && element->hasReuseIdentity()) pendingElements_.push_back(element);
    const CGRect frame = nativeView.frame;
    if ([nativeView isKindOfClass:ImageView_iOS.class]) {
        // Keep requests and decoded images alive across immutable document revisions.
        for (UIView *mounted in _mountedViews) {
            if (mounted.superview == parentView && ![_pendingViews containsObject:mounted] && [mounted isKindOfClass:ImageView_iOS.class] && [(ImageView_iOS *)mounted canReuseForImageView:(ImageView_iOS *)nativeView]) {
                nativeView = mounted;
                break;
            }
        }
    }
    if (nativeView && ![_pendingViews containsObject:nativeView]) {
        [_pendingViews addObject:nativeView];
        [_pendingViewFrames addObject:[NSValue valueWithCGRect:frame]];
    }
    return nativeView != nil;
}


namespace {
class IOSRasterData final : public CustomElementRasterBackend {
public:
    explicit IOSRasterData(CGImageRef image) : image(image) {}
    ~IOSRasterData() override { CGImageRelease(image); }
    size_t memoryCost() const override { return CGImageGetBytesPerRow(image) * CGImageGetHeight(image); }
    const CGImageRef image;
};
}

bool Graphics2D_iOS::prepareRasterImage(const std::shared_ptr<const CustomElementRasterImage>& image) {
    if (!image) return false;
    return bool(image->prepareBackend<IOSRasterData>([&]() -> std::shared_ptr<const IOSRasterData> {
        const auto& png = image->png();
        CFDataRef data = CFDataCreateWithBytesNoCopy(kCFAllocatorDefault, png.data(), png.size(), kCFAllocatorNull);
        if (!data) return {};
        CGImageSourceRef source = CGImageSourceCreateWithData(data, nullptr);
        CFRelease(data);
        if (!source) return {};
        NSDictionary *options = @{(__bridge NSString *)kCGImageSourceShouldCache: @YES,
                                  (__bridge NSString *)kCGImageSourceShouldCacheImmediately: @YES};
        CGImageRef decoded = CGImageSourceCreateImageAtIndex(source, 0, (__bridge CFDictionaryRef)options);
        CFRelease(source);
        return decoded ? std::make_shared<const IOSRasterData>(decoded) : nullptr;
    }));
}

bool Graphics2D_iOS::drawRasterImage(const std::shared_ptr<const CustomElementRasterImage>& image,
    double x, double y, double width, double height) {
    const auto resource = image ? image->backend<IOSRasterData>() : nullptr;
    if (!_context || !resource) return false;
    CGContextSaveGState(_context);
    CGContextTranslateCTM(_context, x, y + height);
    CGContextScaleCTM(_context, 1, -1);
    CGContextDrawImage(_context, CGRectMake(0, 0, width, height), resource->image);
    CGContextRestoreGState(_context);
    return true;
}

} // namespace md
