//
//  Graphics2D_Android.h
//  Markline
//
//  Created by tsuijunxi on 2026/04/04.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef Graphics2D_Android_h
#define Graphics2D_Android_h

#include <jni.h>
#include <vector>

#include "Graphics2D.h"
#include "Font.h"
#include "Color.h"
#include "Font_Android.h"
#include "Color_Android.h"
#include "AndroidRetainedGlyphBackend.h"
#include "AndroidGlyphOutlinePathBackend.h"

namespace md {

struct AndroidGlyphPaintContext {
    AndroidGlyphDrawSink glyphSink;
    AndroidRetainedGlyphPaintOptions glyphOptions;
    std::shared_ptr<AndroidGlyphOutlineCache> outlineCache;
    AndroidGlyphOutlineProvider outlineProvider;
    AndroidGlyphPathSink pathSink;
    AndroidGlyphPathPaintOptions pathOptions;
};

class Graphics2D_Android final : public Graphics2D {
private:
    enum class Action {
        SetFont = 0,
        DrawText = 7,
        FillRect = 10,
        FillRoundRect = 11,
        DrawView = 19,
        DrawBitmap = 20
    };

    bool makeRecord(Action action, jobject arg, const jfloat* args, int argsLen);
    bool recordText(const std::string& text, double x, double baseline);
    RenderPlanPaintResult paintTransaction(const std::shared_ptr<const RenderPlan>& plan, double originX, double originY, const FrameRect* clip);

    std::shared_ptr<Font_Android> font_;
    std::shared_ptr<Color_Android> color_;
    jobject javaGraphics2D_ = nullptr;
    int apiLevel_ = 0;
    AndroidGlyphPaintContext glyphPaint_;

public:
    RenderPlanPaintResult paint(const std::shared_ptr<const RenderPlan>& plan, double originX = 0.0, double originY = 0.0, const FrameRect* clip = nullptr, PaintMode mode = PaintMode::Draw) override;
    bool clipBounds(FrameRect& bounds) const override;

    Graphics2D_Android(jobject javaGraphics2D, int apiLevel);
    ~Graphics2D_Android() override;
    void setGlyphPainting(AndroidGlyphPaintContext context);
    void setTextOpacity(std::vector<GlyphOpacityRange> ranges) { textOpacity_ = std::move(ranges); }
    GlyphPaintResult drawGlyphRun(const GlyphRunPaintRequest& request, PaintMode mode = PaintMode::Draw) override;
private:
    GlyphPaintResult drawGlyphBatch(const GlyphRunPaintRequest& request, PaintMode mode);
    std::vector<GlyphOpacityRange> textOpacity_;
public:

    void setColor(const std::shared_ptr<Color>& color) override;

    std::shared_ptr<Color> getColor() override;

    std::shared_ptr<Font> getFont() override;

    void setFont(const std::shared_ptr<Font>& font) override;

    void fillRect(double x, double y, double width, double height) override;

    void fillRoundedRect(double x, double y, double width, double height, double radiusX, double radiusY) override;

    bool draw(const GraphicsTextPaint& text) override;

    bool draw(const std::shared_ptr<View>& view) override;

    bool drawBitmap(jobject bitmap, double x, double y, double width, double height);

    static bool prepareRasterImage(const std::shared_ptr<const CustomElementRasterImage>& image);
    bool drawRasterImage(const std::shared_ptr<const CustomElementRasterImage>& image, double x, double y, double width, double height) override;

};

}

#endif /* Graphics2D_Android_h */
