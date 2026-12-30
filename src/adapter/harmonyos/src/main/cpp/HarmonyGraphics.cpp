#include "HarmonyGraphics.h"
#include "HarmonySystemFont.h"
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
    harmony_fonts::DrawingFaces* system = nullptr;
    std::unique_ptr<OH_Drawing_Typeface, decltype(&OH_Drawing_TypefaceDestroy)> owned{
        nullptr, OH_Drawing_TypefaceDestroy};
    explicit Face(HarfBuzzFontBlob font) : backing(std::move(font)) {
        if (!backing.bytes() || !backing.byteSize()) throw std::runtime_error("Native Drawing requires font bytes");
        if (!backing.faceIndex && !backing.fontStyle)
            system = harmony_fonts::SystemFonts::instance().typeface(backing.backing);
    }
    std::mutex streamMutex;
    OH_Drawing_Typeface* select(const GlyphRunPaintContract& run) {
        if (system) {
            if (auto* face = system->select(run.glyphs)) return face;
        }
        std::lock_guard<std::mutex> lock(streamMutex);
        if (owned) return owned.get();
        auto* stream = OH_Drawing_MemoryStreamCreate(backing.bytes(), backing.byteSize(), true);
        if (!stream) throw std::bad_alloc();
        // Typeface owns the stream and its bytes, including deferred render-thread use.
        owned.reset(OH_Drawing_TypefaceCreateFromStream(stream, static_cast<int32_t>(backing.faceIndex)));
        if (!owned) throw std::runtime_error("Native Drawing rejected font asset");
        return owned.get();
    }
};
void HarmonyGraphics::BlobDeleter::operator()(OH_Drawing_TextBlob* blob) const noexcept {
    OH_Drawing_TextBlobDestroy(blob);
}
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
    // Replay uses the native glyph buffers and faces, not the source runs.
    blobIndices_.clear();
    // Only resource-backed recordings need the source views.
    const auto& commands = publication_.plan->commands;
    for (size_t i = 0; i < commands.size(); ++i) {
        const auto& item = commands.publishedAt(i);
        if (item.payload.platformView || item.payload.resourceSizing ||
            item.type == FrameRenderCommandType::DrawCustomView) return preparedResult_;
    }
    // Store only the vertical span already used to size the recorder.
    // External commands return above and keep an unknown band.
    recordedBand_.include(extent);
    publication_.plan.reset();
    return preparedResult_;
}
namespace {
bool externalCommand(const FrameRenderCommand& item) {
    return item.payload.platformView || item.payload.resourceSizing ||
           item.type == FrameRenderCommandType::DrawCustomView;
}
}

// The caller keeps the preceding batch alive during comparison. A segment
// owns its native drawing, never a comparison plan or an older graphics root.
size_t HarmonyGraphics::prepareStream(const HarmonyGraphics* previous, const RenderPlan* previousPlan,
                                       uint32_t foreground, RecordingLayer layer) {
    const auto& source = *publication_.plan;
    if (source.commands.size() <= recordingThreshold(layer)) {
        prepare();
        return 0;
    }
    if (!source.validationForPaint().ready()) throw std::runtime_error("Invalid stream drawing");
    if (previous && (previous->publication_.fonts != publication_.fonts || previous->foreground_ != foreground))
        previous = nullptr;
    const auto shared = previous && previousPlan ? source.sharedCommandPrefix(*previousPlan) : 0;
    // A viewport is a retention hint, never a visibility decision for a new
    // frame. Only evict previously validated, identical hosted pages.
    const double cutoff = previous && layer != RecordingLayer::Main
        ? previous->keepFrom_.load(std::memory_order_relaxed) : 0;
    const double revisitTop = cutoff > 0 ? previous->revisitTop_.load(std::memory_order_relaxed) : -1;
    const double revisitBottom = cutoff > 0 ? previous->revisitBottom_.load(std::memory_order_relaxed) : -1;
    bool deferred = false;
    foreground_ = foreground;
    size_t reused = 0;
    for (size_t first = 0; first < source.commands.size();) {
        const size_t end = first + recordingSpan(layer, source.commands.size() - first);
        const size_t index = segments_.size();
        const auto* old = previous && index < previous->segments_.size() ? &previous->segments_[index] : nullptr;
        // Nonzero count certifies the previous segment contained no external
        // commands. Transfer that fact only for the exact same immutable span.
        const bool sharedSegment = end <= shared && old && old->first == first && old->count == end - first;
        const bool external = !sharedSegment && externalCommand(source.commands.publishedAt(first));
        size_t next = sharedSegment ? end : first + 1;
        while (next < end && externalCommand(source.commands.publishedAt(next)) == external) ++next;
        const auto count = next - first;
        std::shared_ptr<HarmonyGraphics> retained;
        if (sharedSegment || (!external && old && previousPlan && old->count == count &&
            source.matchesRecording(first, count, *previousPlan, old->first))) {
            const bool cold = old->deferred.valid();
            const auto& band = cold ? old->deferred : old->drawing->recordedBand_;
            const bool revisited = revisitTop >= 0 && band.bottom + 1 >= revisitTop && band.top - 1 <= revisitBottom;
            if (!revisited && cutoff > 0 && band.valid() && band.bottom + 1 < cutoff) {
                segments_.push_back({first, count, nullptr, band});
                deferred = true;
                first = next;
                continue;
            }
            retained = cold ? std::atomic_load(&old->drawing) : old->drawing;
        }
        if (retained) {
            segments_.push_back({first, count, std::move(retained), {}});
            reused += count;
        } else {
            auto part = source.recordingSlice(first, count, {});
            auto drawing = std::make_shared<HarmonyGraphics>(
                PortableRenderPublication{std::move(part), publication_.fonts}, foreground);
            drawing->prepare();
            segments_.push_back({first, external ? 0 : count, std::move(drawing), {}});
        }
        first = next;
    }
    if (!deferred) publication_.plan.reset();
    return reused;
}

bool HarmonyGraphics::drawTo(OH_Drawing_Canvas* canvas, const FrameRect& clip) {
    if (!canvas) return false;
    if (recording_) return OH_Drawing_CanvasDrawRecordCmdNesting(canvas, recording_) == OH_DRAWING_SUCCESS;
    // Prefetch a third of a viewport above the last draw. A jump into a cold
    // page needs only its immutable command range, never another layout.
    const double margin = std::max(160.0, clip.height / 3.0);
    const bool known = clip.height > 0 && std::isfinite(clip.height) && std::isfinite(clip.y);
    const double top = known ? std::max(0.0, static_cast<double>(clip.y)) : -1.0;
    const double last = lastTop_.exchange(top, std::memory_order_relaxed);
    // If two distant regions were drawn from the same publication, retain
    // one more viewport for its successor. Do not propagate older hints.
    if (last >= 0 && top > last + clip.height) {
        revisitTop_.store(last, std::memory_order_relaxed);
        revisitBottom_.store(last + clip.height, std::memory_order_relaxed);
    }
    keepFrom_.store(std::max(0.0, top - margin), std::memory_order_relaxed);
    for (auto& segment : segments_) {
        if (!segment.deferred.valid()) {
            if (segment.count && segment.drawing->recordedBand_.outside(clip)) continue;
            if (!segment.drawing->drawTo(canvas, clip)) return false;
            continue;
        }
        if (segment.deferred.outside(clip)) continue;
        auto drawing = std::atomic_load(&segment.drawing);
        if (!drawing) {
            auto part = publication_.plan->recordingSlice(segment.first, segment.count, {});
            auto ready = std::make_shared<HarmonyGraphics>(
                PortableRenderPublication{std::move(part), publication_.fonts}, foreground_);
            ready->prepare();
            if (std::atomic_compare_exchange_strong(&segment.drawing, &drawing, ready))
                drawing = std::move(ready);
        }
        if (!drawing->drawTo(canvas, clip)) return false;
    }
    return !segments_.empty();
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
    const auto found = blobIndices_.find(request.run);
    if (found != blobIndices_.end()) return &blobs_[found->second];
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
    Blob result;
    const auto& resolved = face->second->backing;
    result.stroke = !request.containsColorGlyphs && (text.fontStyle & Font::BOLD) && !(resolved.fontStyle & Font::BOLD) ? text.fontSize * 0.025 : 0;
    auto* typeface = face->second->select(*request.run);
    auto* font = OH_Drawing_FontCreate();
    auto* builder = OH_Drawing_TextBlobBuilderCreate();
    if (!font || !builder) {
        if (font) OH_Drawing_FontDestroy(font);
        if (builder) OH_Drawing_TextBlobBuilderDestroy(builder);
        throw std::bad_alloc();
    }
    OH_Drawing_FontSetTypeface(font, typeface);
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
    if (valid) result.native.reset(OH_Drawing_TextBlobBuilderMake(builder));
    OH_Drawing_TextBlobBuilderDestroy(builder); OH_Drawing_FontDestroy(font);
    if (!result.native) return nullptr;
    blobs_.push_back(std::move(result));
    blobIndices_.emplace(request.run, blobs_.size() - 1);
    return &blobs_.back();
}
GlyphPaintResult HarmonyGraphics::drawGlyphRun(const GlyphRunPaintRequest& request, PaintMode mode) {
    GlyphPaintResult result;
    if (request.run && request.run->glyphs.empty() && request.valid()) { result.status = GlyphPaintStatus::Painted; return result; }
    auto* blob = glyphBlob(request);
    if (!blob) { result.retainedGlyphFailure = true; return result; }
    if (mode == PaintMode::Draw && canvas_) {
        OH_Drawing_CanvasAttachBrush(canvas_, brush_);
        if (blob->stroke > 0) { OH_Drawing_PenSetWidth(pen_, blob->stroke); OH_Drawing_CanvasAttachPen(canvas_, pen_); }
        OH_Drawing_CanvasDrawTextBlob(canvas_, blob->native.get(), request.originX, request.originY);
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
