#pragma once

#include "Graphics2D.h"
#include "RecordingPolicy.h"
#include "PortableRenderAccess.h"
#include <native_drawing/drawing_types.h>
#include <atomic>
#include <map>
#include <memory>
#include <vector>

namespace md {

// One immutable publication, interpreted by the shared RenderPlanPainter.
// Drawing objects stay native; ArkTS never receives glyph/path/PNG arrays.
class HarmonyGraphics final : public Graphics2D {
public:
    HarmonyGraphics(PortableRenderPublication publication, uint32_t foreground);
    ~HarmonyGraphics() override;
    RenderPlanPaintResult prepare();
    bool segmented() const { return !segments_.empty(); }
    size_t prepareStream(const HarmonyGraphics* previous, const RenderPlan* previousPlan,
                         uint32_t foreground, RecordingLayer layer);
    bool drawTo(OH_Drawing_Canvas* canvas, const FrameRect& clip);
    RenderPlanPaintResult paint(const std::shared_ptr<const RenderPlan>& plan, double x, double y,
        const FrameRect* clip, PaintMode mode) override;
    bool clipBounds(FrameRect& bounds) const override;
    void setColor(const std::shared_ptr<Color>& color) override;
    std::shared_ptr<Color> getColor() override { return color_; }
    std::shared_ptr<Font> getFont() override { return font_; }
    void setFont(const std::shared_ptr<Font>& font) override { font_ = font; }
    void fillRect(double x, double y, double width, double height) override;
    void fillRoundedRect(double x, double y, double width, double height, double rx, double ry) override;
    bool draw(const GraphicsTextPaint& text) override;
    GlyphPaintResult drawGlyphRun(const GlyphRunPaintRequest& request, PaintMode mode) override;
    bool draw(const std::shared_ptr<View>& view) override;
    bool drawRasterImage(const std::shared_ptr<const CustomElementRasterImage>& image, double x, double y, double width, double height) override;

private:
    struct Segment {
        // Offsets refer to the owning batch's layer. Zero count marks a resource segment.
        size_t first;
        size_t count;
        std::shared_ptr<HarmonyGraphics> drawing;
        // A valid band marks a deferred page. Only those slots can be filled
        // after publication, using atomic shared_ptr operations.
        RecordingBand deferred;
    };
    // Retention hints only. Reuse always requires an exact command match.
    std::atomic<double> keepFrom_{0};
    std::atomic<double> lastTop_{-1}, revisitTop_{-1}, revisitBottom_{-1};
    uint32_t foreground_ = 0;
    std::vector<Segment> segments_;
    RecordingBand recordedBand_;
    struct Face;
    struct BlobDeleter {
        void operator()(OH_Drawing_TextBlob* blob) const noexcept;
    };
    struct Blob {
        std::unique_ptr<OH_Drawing_TextBlob, BlobDeleter> native;
        double stroke = 0;
    };
    Blob* glyphBlob(const GlyphRunPaintRequest& request);
    PortableRenderPublication publication_;
    std::shared_ptr<Color> color_;
    std::shared_ptr<Font> font_;
    std::map<std::string, std::shared_ptr<Face>> faces_;
    // The map pins a run only during recording. Indices survive vector growth.
    std::map<std::shared_ptr<const GlyphRunPaintContract>, size_t> blobIndices_;
    std::vector<Blob> blobs_;
    OH_Drawing_Canvas* canvas_ = nullptr;
    OH_Drawing_Brush* brush_ = nullptr;
    OH_Drawing_Pen* pen_ = nullptr;
    OH_Drawing_RecordCmd* recording_ = nullptr;
    RenderPlanPaintResult preparedResult_;
    bool unsupported_ = false;
};
}
