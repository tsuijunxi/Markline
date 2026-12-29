//
//  PortablePaintList.cpp
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "PortablePaintList.h"
#include "PortablePlatform.h"
#include "PortableImageElement.h"
#include "PortableCustomElementProvider.h"
#include "Graphics2D.h"
#include "RenderPlanPainter.h"
#include "HarfBuzz.h"
#include "Font.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>
#include <utility>

namespace md {
namespace {
struct CachedGlyph {
    uint32_t index;
    adapters::HarfBuzzGlyphDrawing drawing;
};

class PaintRecorder final : public Graphics2D {
public:
    PaintRecorder(PortablePaintList& output, std::shared_ptr<const PortableFontCollection> fonts, uint32_t foreground,
                  PortablePathCache* cache, const PortablePathCache* previous, PortablePathCache::Layer* layer)
        : cache_(fonts->hasFixedCatalog() ? cache : nullptr), previous_(previous), layer_(layer), output_(output), fonts_(std::move(fonts)), color_(std::make_shared<PortableColor>(foreground)) {}
    RenderPlanPaintResult paint(const std::shared_ptr<const RenderPlan>& plan, double x, double y,
        const FrameRect* clip, PaintMode mode) override {
        auto result = RenderPlanPainter(*plan, *this, x, y, clip, mode).paint();
        if (unsupported_) result.publishable = false;
        if (!result.publishable && !failure_.empty()) result.stableLineFailureReason = failure_;
        return result;
    }
    bool clipBounds(FrameRect&) const override { return false; }
    void setColor(const std::shared_ptr<Color>& color) override {
        if (color && !std::dynamic_pointer_cast<PortableColor>(color)) throw std::invalid_argument("color belongs to another adapter");
        color_ = color;
    }
    std::shared_ptr<Color> getColor() override { return color_; }
    std::shared_ptr<Font> getFont() override { return font_; }
    void setFont(const std::shared_ptr<Font>& font) override { font_ = font; }
    void fillRect(double x, double y, double width, double height) override {
        fillRoundedRect(x, y, width, height, 0, 0);
    }
    bool drawRasterImage(const std::shared_ptr<const CustomElementRasterImage>& image, double x, double y, double width, double height) override {
        if (!image) return false;
        auto found = rasters_.find(image.get());
        if (found == rasters_.end()) {
            if (output_.resources.size() >= UINT32_MAX) return false;
            PortablePaintResource resource;
            resource.png = std::shared_ptr<const std::vector<uint8_t>>(image, &image->png());
            const auto index = static_cast<uint32_t>(output_.resources.size());
            output_.resources.push_back(std::move(resource));
            found = rasters_.emplace(image.get(), index).first;
        }
        MarklinePaintItem item{};
        item.kind = MARKLINE_PAINT_PNG; item.argb = 0xffffffff; item.resource_index = found->second;
        item.x = x; item.y = y; item.width = width; item.height = height;
        output_.items.push_back(item);
        return true;
    }
    void fillRoundedRect(double x, double y, double width, double height, double rx, double ry) override {
        if (width <= 0 || height <= 0) return;
        MarklinePaintItem item{};
        item.x = x; item.y = y; item.width = width; item.height = height;
        item.radius_x = rx; item.radius_y = ry;
        item.kind = MARKLINE_PAINT_RECT; item.argb = argb(); item.resource_index = UINT32_MAX;
        output_.items.push_back(item);
    }
    bool draw(const GraphicsTextPaint& text) override {
        if (text.text.empty()) return true;
        if (!text.spans.empty() || text.clipped) { failure_ = "legacy styled/clipped text requires retained geometry"; return false; }
        const auto runs = shapePortableText(text.text, font_, text.x, text.baseline, &failure_);
        if (runs.empty()) { if (failure_.empty()) failure_ = "legacy text shaping failed"; return false; }
        for (const auto& run : runs) if (drawGlyphRun(run, PaintMode::Draw).status != GlyphPaintStatus::Painted) return false;
        return true;
    }
    bool draw(const std::shared_ptr<View>& view) override { if (std::dynamic_pointer_cast<PortableImageElement>(view) || std::dynamic_pointer_cast<PortablePreparedElementView>(view)) return true; unsupported_ = true; failure_ = "native attachment requires host mounting"; return false; }
    GlyphPaintResult drawGlyphRun(const GlyphRunPaintRequest& request, PaintMode mode) override {
        GlyphPaintResult result;
        result.glyphPathRequired = true;
        if (!request.valid() || !request.run) { failure_ = "invalid retained glyph request"; return result; }
        if (request.fontGeneration != fonts_->generation()) { failure_ = "font generation mismatch"; return result; }
        const auto& text = request.run->textPaint;
        PlatformFontBridgeRequest fontRequest;
        fontRequest.familyName = text.fontName;
        fontRequest.fontStyle = text.fontStyle;
        fontRequest.fontSize = static_cast<int>(text.fontSize);
        fontRequest.fontGeneration = request.fontGeneration;
        auto font = fonts_->resolveFont(fontRequest);
        if (!font.isValid() || !std::isfinite(text.fontSize) || text.fontSize <= 0) {
            failure_ = "unavailable retained glyph font: " + text.fontName; return result;
        }
        const double scale = text.fontSize / font.unitsPerEm;
        const double skew = (text.fontStyle & Font::ITALIC) && !(font.fontStyle & Font::ITALIC) ? scale * 0.21255656167 : 0;
        const double stroke = (text.fontStyle & Font::BOLD) && !(font.fontStyle & Font::BOLD) ? text.fontSize * 0.025 : 0;
        for (const auto& glyph : request.run->glyphs) {
            const auto key = std::make_pair(font.fingerprint, glyph.glyphId);
            auto found = glyphs_.find(key);
            if (found == glyphs_.end()) {
                PortablePaintResource resource;
                adapters::HarfBuzzGlyphDrawing drawing;
                if (!reuseOutline(key, resource, drawing))
                    drawing = fonts_->glyphDrawing(fontRequest, font, glyph.glyphId);
                if (!drawing.ready) { failure_ = "glyph resource unavailable: " + font.familyName + ":" + std::to_string(glyph.glyphId); result.glyphPathFailed = true; return result; }
                if (output_.resources.size() >= UINT32_MAX) throw std::length_error("too many glyph resources");
                if (cache_ && cache_->paths.size() < PortablePathCache::maxPaths && !drawing.outline.commands.empty() && drawing.png.empty()) {
                    resource.slot = static_cast<uint32_t>(cache_->paths.size() + 1);
                    const auto inserted = cache_->paths.emplace(key, PortablePathCache::Entry{
                        resource.slot, drawing.imageX, drawing.imageY, drawing.imageWidth, drawing.imageHeight});
                    if (layer_) layer_->push_back(&*inserted.first);
                }
                if (!drawing.png.empty()) resource.png = std::make_shared<const std::vector<uint8_t>>(std::move(drawing.png));
                resource.commands.reserve(drawing.outline.commands.size());
                for (const auto& command : drawing.outline.commands) resource.commands.push_back({
                    command.x1, command.y1, command.x2, command.y2, command.x3, command.y3, static_cast<uint32_t>(command.verb)});
                const auto index = static_cast<uint32_t>(output_.resources.size());
                output_.resources.push_back(std::move(resource));
                // Contours/PNG are owned by the output, not duplicated in the cache.
                std::vector<GlyphOutlineCommand>().swap(drawing.outline.commands);
                found = glyphs_.emplace(key, CachedGlyph{index, std::move(drawing)}).first;
            }
            const auto& cached = found->second;
            const auto& resource = output_.resources[cached.index];
            if (!resource.png && !resource.slot && resource.commands.empty()) continue;
            if (mode == PaintMode::Validate) continue;
            MarklinePaintItem item{};
            item.argb = argb(); item.resource_index = cached.index;
            item.origin_x = request.originX + glyph.x;
            item.origin_y = request.originY + glyph.y;
            item.scale_x = scale; item.scale_y = -scale; item.skew_x = skew;
            item.stroke_width = stroke;
            const auto& ink = cached.drawing;
            item.x = item.origin_x + scale * ink.imageX + std::min(skew * -ink.imageY, skew * (-ink.imageY - ink.imageHeight));
            item.y = item.origin_y + scale * ink.imageY;
            item.width = scale * ink.imageWidth + std::abs(skew * ink.imageHeight);
            item.height = scale * ink.imageHeight;
            if (resource.png) {
                item.kind = MARKLINE_PAINT_PNG;
            } else {
                item.kind = MARKLINE_PAINT_PATH;
                item.x -= stroke / 2; item.y -= stroke / 2;
                item.width += stroke; item.height += stroke;
            }
            output_.items.push_back(item);
        }
        result.status = GlyphPaintStatus::Painted;
        result.usedGlyphPath = true;
        return result;
    }
private:
    uint32_t argb() const {
        const auto color = std::dynamic_pointer_cast<PortableColor>(color_);
        return color ? color->argb : 0xff1f2937;
    }
    PortablePathCache* cache_;
    const PortablePathCache* previous_;

    // Position, transforms, stroke and color still come from the new run.
    bool reuseOutline(const PortablePathCache::Key& key, PortablePaintResource& resource,
                      adapters::HarfBuzzGlyphDrawing& drawing) {
        if (!cache_) return false;
        auto found = cache_->paths.find(key);
        if (found == cache_->paths.end()) {
            if (!previous_ || cache_->paths.size() >= PortablePathCache::maxPaths) return false;
            const auto prior = previous_->paths.find(key);
            if (prior == previous_->paths.end()) return false;
            auto entry = prior->second;
            resource.previousSlot = entry.slot;
            entry.slot = static_cast<uint32_t>(cache_->paths.size() + 1);
            found = cache_->paths.emplace(key, entry).first;
        }
        if (layer_) layer_->push_back(&*found);
        const auto& ink = found->second;
        resource.slot = ink.slot;
        drawing.imageX = ink.x; drawing.imageY = ink.y;
        drawing.imageWidth = ink.width; drawing.imageHeight = ink.height;
        drawing.ready = true;
        return true;
    }
    PortablePathCache::Layer* layer_;
    PortablePaintList& output_;
    std::shared_ptr<const PortableFontCollection> fonts_;
    std::shared_ptr<Color> color_;
    std::shared_ptr<Font> font_;
    std::map<std::pair<std::string, uint32_t>, CachedGlyph> glyphs_;
    std::map<const CustomElementRasterImage*, uint32_t> rasters_;
    bool unsupported_ = false;
    std::string failure_;
};
} // namespace

std::unique_ptr<PortablePaintList> PortablePaintList::create(const std::shared_ptr<const RenderPlan>& plan,
    const std::shared_ptr<const PortableFontCollection>& fonts, uint32_t foreground, std::string* failure,
    PortablePathCache* cache, const PortablePathCache* previous, PortablePathCache::Layer* layer) {
    if (!plan || !fonts) return {};
    auto output = std::unique_ptr<PortablePaintList>(new PortablePaintList());
    if (plan->commands.empty()) return output;
    PortablePlatformScope scope(fonts);
    PaintRecorder recorder(*output, fonts, foreground, cache, previous, layer);
    const auto result = recorder.paint(plan, 0, 0, nullptr, PaintMode::Draw);
    if (!result.publishable) {
        if (failure) *failure = result.stableLineFailureReason;
        return {};
    }
    return output;
}
} // namespace md
