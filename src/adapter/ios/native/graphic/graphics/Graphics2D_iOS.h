//
//  Graphics2D_iOS.h
//  Markline
//
//  Created by tsuijunxi on 19/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#if defined(__APPLE__)

#ifndef Graphics2D_iOS_h
#define Graphics2D_iOS_h

#import <UIKit/UIKit.h>

#include "Graphics2D.h"
#include <vector>
#include "GlyphRunPaint.h"
#include "DiagnosticTrace.h"
#include "Font.h"
#include "Color.h"
#include "View.h"
#include "Font_iOS.h"
#include "Color_iOS.h"
#include "PlatformFontProvider_iOS.h"
#include <CoreGraphics/CoreGraphics.h>


namespace md {

#if MARKLINE_STREAM_PROFILING_ENABLED
namespace diagnostics {
// Main-thread sample-only observation, restricted to this host's descendant views.
// Configure/clear on main; the host is weak and the callback must not retain it.
void setSamplePaintObserver(UIView* host, void (^observer)(bool mainHost, double milliseconds));
}
#endif

struct RetainedGlyphPaintOptions {
    uint64_t currentFontGeneration = 0;
    uint64_t currentProviderRolloverGeneration = 0;
    uint64_t currentProviderRolloverSequence = 0;
    bool supportsColorGlyphs = true;
};

class View_iOS;

class Graphics2D_iOS final : public Graphics2D {
public:
    __weak UIView *parentView;
private:
    CGContextRef _context;
    CGFloat _scale;
    std::shared_ptr<Font_iOS> _font;
    std::shared_ptr<Color_iOS> _color;
    NSMutableArray<UIView *> *_mountedViews;
    NSMutableArray<UIView *> *_pendingViews;
    NSMutableArray<NSValue *> *_mountedViewFrames;
    NSMutableArray<NSValue *> *_pendingViewFrames;
    std::vector<std::shared_ptr<View_iOS>> mountedElements_, pendingElements_;
    struct PaintFonts;
    PaintFonts* paintFonts_ = nullptr;
    GlyphFontCreateResolver fontResolver_;
    RetainedGlyphPaintOptions glyphOptions_;
private:
    static CGColorRef createColor(uint32_t rgba);
    void beginViewMountTransaction();
    void finishViewMountTransaction(bool publishable);
    
public:
    RenderPlanPaintResult paint(const std::shared_ptr<const RenderPlan>& plan, double originX = 0.0, double originY = 0.0, const FrameRect* clip = nullptr, PaintMode mode = PaintMode::Draw) override;
    bool hasMountedViews() const { return _mountedViews.count != 0; }
    static CGRect visibleRect(UIView* view);
    // Conservative raster viewport. Navigation/window occlusion belongs to UIKit compositing,
    // not a persistent backing-surface clip. Nested scrolling bounds still constrain the work.
    static CGRect paintViewportRect(UIView* view);

    Graphics2D_iOS(CGContextRef context, CGFloat scale);
    Graphics2D_iOS(CGContextRef context);
    Graphics2D_iOS();
    ~Graphics2D_iOS();
    
    void setContext(CGContextRef context);
    CGContextRef nativeContext() const { return _context; }
    bool clipBounds(FrameRect& bounds) const override;
    void setGlyphPainting(GlyphFontCreateResolver resolver, RetainedGlyphPaintOptions options = {});
    GlyphPaintResult drawGlyphRun(const GlyphRunPaintRequest& request, PaintMode mode = PaintMode::Draw) override;
    
    void setTextOpacity(std::vector<GlyphOpacityRange> ranges) { textOpacity_ = std::move(ranges); }
    void setColor(const std::shared_ptr<Color>& color) override;

    std::shared_ptr<Color> getColor() override;

    std::shared_ptr<Font> getFont() override;

    void setFont(const std::shared_ptr<Font>& font) override;

    void fillRect(double x, double y, double width, double height) override;

    void fillRoundedRect(double x, double y, double width, double height, double radiusX, double radiusY) override;

    bool draw(const GraphicsTextPaint& text) override;
    
    bool draw(const std::shared_ptr<View>& view) override;

    static bool prepareRasterImage(const std::shared_ptr<const CustomElementRasterImage>& image);
    bool drawRasterImage(const std::shared_ptr<const CustomElementRasterImage>& image, double x, double y, double width, double height) override;
private:
    std::vector<GlyphOpacityRange> textOpacity_;
    
};

}

#endif /* Graphics2D_iOS_h */
#endif  // __OS_iOS__
