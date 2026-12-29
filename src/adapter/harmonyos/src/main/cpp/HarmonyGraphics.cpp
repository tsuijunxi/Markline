#include "HarmonyGraphics.h"
#include "PortablePlatform.h"
#include "PortableImageElement.h"
#include "PortableCustomElementProvider.h"
#include "RenderPlanPainter.h"
#include "GlyphRunPaint.h"
#include "Font.h"
#include "CustomElementRasterImage.h"
#include <native_drawing/drawing_pixel_map.h>
#include <multimedia/image_framework/image/image_source_native.h>
#include <multimedia/image_framework/image/pixelmap_native.h>
#include <native_drawing/drawing_brush.h>
#include <native_drawing/drawing_pen.h>
#include <native_drawing/drawing_canvas.h>
#include <native_drawing/drawing_font.h>
#include <native_drawing/drawing_memory_stream.h>
#include <native_drawing/drawing_rect.h>
#include <native_drawing/drawing_record_cmd.h>
#include <native_drawing/drawing_round_rect.h>
#include <native_drawing/drawing_text_blob.h>
#include <native_drawing/drawing_typeface.h>
#include <cmath>
#include <algorithm>
#include <limits>
#include <mutex>
#include <stdexcept>

namespace md {
struct HarmonyGraphics::Face {
    HarfBuzzFontBlob backing;
    OH_Drawing_Typeface* native = nullptr;
    explicit Face(HarfBuzzFontBlob font) : backing(std::move(font)) {
        if (!backing.bytes() || !backing.byteSize()) throw std::runtime_error("Native Drawing requires font bytes");
        auto* stream = OH_Drawing_MemoryStreamCreate(backing.bytes(), backing.byteSize(), true);
        if (!stream) throw std::bad_alloc();
        // Typeface owns the stream and its bytes, including deferred render-thread use.
        native = OH_Drawing_TypefaceCreateFromStream(stream, static_cast<int32_t>(backing.faceIndex));
        if (!native) throw std::runtime_error("Native Drawing rejected font asset");
    }
    ~Face() { if (native) OH_Drawing_TypefaceDestroy(native); }
};
struct HarmonyGraphics::Blob {
    std::shared_ptr<const GlyphRunPaintContract> run;
    std::shared_ptr<Face> face;
    OH_Drawing_TextBlob* native = nullptr;
    double stroke = 0;
    ~Blob() { if (native) OH_Drawing_TextBlobDestroy(native); }
};
HarmonyGraphics::HarmonyGraphics(PortableRenderPublication publication, uint32_t foreground)
    : publication_(std::move(publication)), color_(std::make_shared<PortableColor>(foreground)) {
    brush_ = OH_Drawing_BrushCreate(); pen_ = OH_Drawing_PenCreate();
    if (!brush_ || !pen_) {
        if (brush_) OH_Drawing_BrushDestroy(brush_);
        if (pen_) OH_Drawing_PenDestroy(pen_);
        throw std::bad_alloc();
    }
    OH_Drawing_BrushSetAntiAlias(brush_, true); OH_Drawing_PenSetAntiAlias(pen_, true);
    setColor(color_);
}
HarmonyGraphics::~HarmonyGraphics() {
    if (recording_) OH_Drawing_RecordCmdDestroy(recording_);
    if (brush_) OH_Drawing_BrushDestroy(brush_);
    if (pen_) OH_Drawing_PenDestroy(pen_);
}
RenderPlanPaintResult HarmonyGraphics::prepare() {
    if (recording_) return preparedResult_;
    PortablePlatformScope scope(publication_.fonts);
    // Build a native immutable command list before publication. Frame callbacks
    // replay it through the system canvas, never re-walk glyphs in ArkTS.
    const auto extent = publication_.plan->damageFrom(RenderPlan{});
    const double width = std::max(1.0, std::ceil(std::max(publication_.plan->layoutWidth, extent.x + extent.width)));
    const double height = std::max(1.0, std::ceil(extent.y + extent.height));
    if (width > INT32_MAX || height > INT32_MAX) throw std::length_error("Native recording bounds exceed platform limits");
    auto* recorder = OH_Drawing_RecordCmdUtilsCreate();
    if (!recorder) throw std::bad_alloc();
    try {
        if (OH_Drawing_RecordCmdUtilsBeginRecording(recorder, static_cast<int32_t>(width), static_cast<int32_t>(height), &canvas_) != OH_DRAWING_SUCCESS || !canvas_)
            throw std::runtime_error("Native command recording unavailable");
        preparedResult_ = paint(publication_.plan, 0, 0, nullptr, PaintMode::Draw);
        canvas_ = nullptr;
        if (!preparedResult_.publishable) throw std::runtime_error("Native drawing publication rejected");
        if (OH_Drawing_RecordCmdUtilsFinishRecording(recorder, &recording_) != OH_DRAWING_SUCCESS || !recording_)
            throw std::runtime_error("Native command recording failed");
    } catch (...) { canvas_ = nullptr; OH_Drawing_RecordCmdUtilsDestroy(recorder); throw; }
    OH_Drawing_RecordCmdUtilsDestroy(recorder);
    // A block plan may alias the entire old document split. Text blobs own their
    // glyph runs and faces; only resource-backed recordings need the source views.
    const auto& commands = publication_.plan->commands;
    for (size_t i = 0; i < commands.size(); ++i) {
        const auto& item = commands.publishedAt(i);
        if (item.payload.platformView || item.payload.resourceSizing ||
            item.type == FrameRenderCommandType::DrawCustomView) return preparedResult_;
    }
    publication_.plan.reset();
    return preparedResult_;
}
RenderPlanPaintResult HarmonyGraphics::drawTo(OH_Drawing_Canvas* canvas, const FrameRect&) {
    auto result = preparedResult_;
    if (!recording_ || !canvas || OH_Drawing_CanvasDrawRecordCmdNesting(canvas, recording_) != OH_DRAWING_SUCCESS) {
        result.publishable = false; result.stableLineFailureReason = "native-command-replay-failed";
    }
    return result;
}

RenderPlanPaintResult HarmonyGraphics::paint(const std::shared_ptr<const RenderPlan>& plan,
    double x, double y, const FrameRect* clip, PaintMode mode) {
    if (!plan) throw std::invalid_argument("Missing native RenderPlan");
    auto result = RenderPlanPainter(*plan, *this, x, y, clip, mode).paint();
    if (unsupported_) { result.publishable = false; result.stableLineFailureReason = "unsupported-native-drawing-command"; }
    return result;
}
bool HarmonyGraphics::clipBounds(FrameRect& bounds) const {
    if (!canvas_) return false;
    auto* rect = OH_Drawing_RectCreate(0, 0, 0, 0);
    if (!rect) return false;
    OH_Drawing_CanvasGetLocalClipBounds(canvas_, rect);
    bounds = {OH_Drawing_RectGetLeft(rect), OH_Drawing_RectGetTop(rect), OH_Drawing_RectGetWidth(rect), OH_Drawing_RectGetHeight(rect)};
    OH_Drawing_RectDestroy(rect); return true;
}
void HarmonyGraphics::setColor(const std::shared_ptr<Color>& color) {
    const auto native = std::dynamic_pointer_cast<PortableColor>(color);
    if (color && !native) throw std::invalid_argument("Color belongs to another backend");
    color_ = color;
    const uint32_t argb = native ? native->argb : 0xff1f2937;
    OH_Drawing_BrushSetColor(brush_, argb); OH_Drawing_PenSetColor(pen_, argb);
}
void HarmonyGraphics::fillRect(double x, double y, double width, double height) {
    fillRoundedRect(x, y, width, height, 0, 0);
}
void HarmonyGraphics::fillRoundedRect(double x, double y, double width, double height, double rx, double ry) {
    if (!canvas_ || width <= 0 || height <= 0) return;
    auto* rect = OH_Drawing_RectCreate(x, y, x + width, y + height);
    if (!rect) throw std::bad_alloc();
    OH_Drawing_CanvasAttachBrush(canvas_, brush_);
    if (rx > 0 || ry > 0) {
        auto* rounded = OH_Drawing_RoundRectCreate(rect, rx, ry);
        if (!rounded) { OH_Drawing_RectDestroy(rect); throw std::bad_alloc(); }
        OH_Drawing_CanvasDrawRoundRect(canvas_, rounded); OH_Drawing_RoundRectDestroy(rounded);
    } else OH_Drawing_CanvasDrawRect(canvas_, rect);
    OH_Drawing_CanvasDetachBrush(canvas_); OH_Drawing_RectDestroy(rect);
}
HarmonyGraphics::Blob* HarmonyGraphics::glyphBlob(const GlyphRunPaintRequest& request) {
    const auto found = blobs_.find(request.run.get());
    if (found != blobs_.end()) return found->second.get();
    if (!request.valid() || !request.run || request.fontGeneration != publication_.fonts->generation()) return nullptr;
    const auto& text = request.run->textPaint;
    PlatformFontBridgeRequest fontRequest;
    fontRequest.familyName = text.fontName; fontRequest.fontStyle = text.fontStyle;
    fontRequest.fontSize = static_cast<int>(text.fontSize); fontRequest.fontGeneration = request.fontGeneration;
    auto asset = publication_.fonts->resolveFont(fontRequest);
    if (!asset.isValid() || !std::isfinite(text.fontSize) || text.fontSize <= 0 ||
        request.run->glyphs.size() > static_cast<size_t>(std::numeric_limits<int32_t>::max())) return nullptr;
    const auto key = std::to_string(request.fontGeneration) + ":" + asset.fingerprint + ":" +
        std::to_string(asset.faceIndex) + ":" + std::to_string(asset.fontStyle);
    auto face = faces_.find(key);
    if (face == faces_.end()) {
        // Native typefaces are immutable. Share them across active publications
        // so a stream does not reload fonts and invalidate glyph caches each time.
        static std::mutex mutex;
        static std::map<std::string, std::weak_ptr<Face>> activeFaces;
        std::lock_guard<std::mutex> lock(mutex);
        for (auto it = activeFaces.begin(); it != activeFaces.end();) {
            if (it->second.expired()) it = activeFaces.erase(it); else ++it;
        }
        auto shared = activeFaces[key].lock();
        if (!shared) { shared = std::make_shared<Face>(std::move(asset)); activeFaces[key] = shared; }
        face = faces_.emplace(key, std::move(shared)).first;
    }
    auto result = std::unique_ptr<Blob>(new Blob);
    result->run = request.run; result->face = face->second;
    const auto& resolved = result->face->backing;
    result->stroke = !request.containsColorGlyphs && (text.fontStyle & Font::BOLD) && !(resolved.fontStyle & Font::BOLD) ? text.fontSize * 0.025 : 0;
    auto* font = OH_Drawing_FontCreate();
    auto* builder = OH_Drawing_TextBlobBuilderCreate();
    if (!font || !builder) {
        if (font) OH_Drawing_FontDestroy(font);
        if (builder) OH_Drawing_TextBlobBuilderDestroy(builder);
        throw std::bad_alloc();
    }
    OH_Drawing_FontSetTypeface(font, resolved.isValid() ? result->face->native : nullptr);
    OH_Drawing_FontSetTextSize(font, text.fontSize);
    OH_Drawing_FontSetSubpixel(font, true); OH_Drawing_FontSetLinearText(font, true);
    OH_Drawing_FontSetBaselineSnap(font, false);
    if ((text.fontStyle & Font::ITALIC) && !(resolved.fontStyle & Font::ITALIC)) OH_Drawing_FontSetTextSkewX(font, -0.21255656167f);
    const auto* buffer = OH_Drawing_TextBlobBuilderAllocRunPos(builder, font, static_cast<int32_t>(request.run->glyphs.size()), nullptr);
    bool valid = buffer && buffer->glyphs && buffer->pos;
    if (valid) for (size_t i = 0; i < request.run->glyphs.size(); ++i) {
        const auto& glyph = request.run->glyphs[i];
        if (glyph.glyphId > UINT16_MAX) { valid = false; break; }
        buffer->glyphs[i] = static_cast<uint16_t>(glyph.glyphId);
        buffer->pos[i * 2] = glyph.x; buffer->pos[i * 2 + 1] = glyph.y;
    }
    if (valid) result->native = OH_Drawing_TextBlobBuilderMake(builder);
    OH_Drawing_TextBlobBuilderDestroy(builder); OH_Drawing_FontDestroy(font);
    if (!result->native) return nullptr;
    auto* pointer = result.get(); blobs_.emplace(request.run.get(), std::move(result)); return pointer;
}
GlyphPaintResult HarmonyGraphics::drawGlyphRun(const GlyphRunPaintRequest& request, PaintMode mode) {
    GlyphPaintResult result;
    if (request.run && request.run->glyphs.empty() && request.valid()) { result.status = GlyphPaintStatus::Painted; return result; }
    auto* blob = glyphBlob(request);
    if (!blob) { result.retainedGlyphFailure = true; return result; }
    if (mode == PaintMode::Draw && canvas_) {
        OH_Drawing_CanvasAttachBrush(canvas_, brush_);
        if (blob->stroke > 0) { OH_Drawing_PenSetWidth(pen_, blob->stroke); OH_Drawing_CanvasAttachPen(canvas_, pen_); }
        OH_Drawing_CanvasDrawTextBlob(canvas_, blob->native, request.originX, request.originY);
        if (blob->stroke > 0) OH_Drawing_CanvasDetachPen(canvas_);
        OH_Drawing_CanvasDetachBrush(canvas_);
    }
    result.status = GlyphPaintStatus::Painted; return result;
}
bool HarmonyGraphics::draw(const GraphicsTextPaint& text) {
    if (text.text.empty()) return true;
    if (!text.spans.empty() || text.clipped) return false;
    auto runs = shapePortableText(text.text, font_, text.x, text.baseline);
    if (runs.empty()) return false;
    for (const auto& run : runs) if (drawGlyphRun(run, canvas_ ? PaintMode::Draw : PaintMode::Validate).status != GlyphPaintStatus::Painted) return false;
    return true;
}
bool HarmonyGraphics::draw(const std::shared_ptr<View>& view) {
    if (!std::dynamic_pointer_cast<PortableImageElement>(view) && !std::dynamic_pointer_cast<PortablePreparedElementView>(view)) unsupported_ = true;
    return !unsupported_;
}
namespace {
class HarmonyRasterData final : public CustomElementRasterBackend {
public:
    OH_PixelmapNative* pixels=nullptr;
    OH_Drawing_PixelMap* drawing=nullptr;
    size_t bytes=0;
    ~HarmonyRasterData() override {
        if(drawing) OH_Drawing_PixelMapDissolve(drawing);
        if(pixels) OH_PixelmapNative_Release(pixels);
    }
    size_t memoryCost() const override {return bytes;}
};
}
bool HarmonyGraphics::drawRasterImage(const std::shared_ptr<const CustomElementRasterImage>& image,
    double x,double y,double width,double height) {
    if(!image) return false;
    // This path records once in prepare(); drawTo() only replays the recording.
    if(!canvas_) return true;
    const auto resource=image->prepareBackend<HarmonyRasterData>([&]() -> std::shared_ptr<const HarmonyRasterData> {
        OH_ImageSourceNative* source=nullptr;
        OH_DecodingOptions* options=nullptr;
        const auto& bytes=image->png();
        if(OH_ImageSourceNative_CreateFromData(const_cast<uint8_t*>(bytes.data()),bytes.size(),&source)!=IMAGE_SUCCESS || !source) return {};
        auto product=std::make_shared<HarmonyRasterData>();
        const auto optionStatus=OH_DecodingOptions_Create(&options);
        const auto status=optionStatus==IMAGE_SUCCESS && options ? OH_ImageSourceNative_CreatePixelmap(source,options,&product->pixels) : optionStatus;
        if(options) OH_DecodingOptions_Release(options);
        OH_ImageSourceNative_Release(source);
        if(status!=IMAGE_SUCCESS || !product->pixels) return {};
        product->drawing=OH_Drawing_PixelMapGetFromOhPixelMapNative(product->pixels);
        if(!product->drawing) return {};
        product->bytes=size_t(image->pixelWidth())*image->pixelHeight()*4;
        return product;
    });
    if(!resource) return false;
    auto* destination=OH_Drawing_RectCreate(x,y,x+width,y+height);
    if(!destination) return false;
    OH_Drawing_CanvasDrawPixelMapRect(canvas_,resource->drawing,nullptr,destination,nullptr);
    OH_Drawing_RectDestroy(destination);
    return true;
}

}
