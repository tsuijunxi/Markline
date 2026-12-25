//
//  PortablePlatform.cpp
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "PortablePlatform.h"
#include "FactoryProvider.h"
#include "Font.h"
#include "TextLayout.h"
#include "Rectangle2D.h"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace md {
namespace {
thread_local std::shared_ptr<const PortableFontCollection> activeFonts;

class PortableFont final : public Font {
public:
    PortableFont(std::shared_ptr<const PortableFontCollection> collection, std::string family, int style, int size)
        : collection(std::move(collection)), family(std::move(family)), style(style), size(size), runtime(this->collection->createTextRuntime()) {}
    int getSize() override { return size; }
    const std::shared_ptr<const PortableFontCollection> collection;
    const std::string family;
    const int style;
    const int size;
    const std::shared_ptr<FontFallbackRuntime> runtime;
};

class PortableBounds final : public Rectangle2D {
public:
    PortableBounds(double width, double ascent, double descent) : width(width), ascent(ascent), descent(descent) {}
    double getX() override { return 0; }
    double getY() override { return -ascent; }
    double getWidth() override { return width; }
    double getHeight() override { return ascent + descent; }
    double width, ascent, descent;
};

class PortableTextLayout final : public TextLayout {
public:
    PortableTextLayout(const std::string& text, const PortableFont& font) {
        FontFallbackRuntimeOptions options;
        options.platform = PlatformFontBridgeKind::PortableFontData;
        options.fontGeneration = font.collection->generation();
        options.allowFallbackShaper = false;
        options.requireRealShaping = true;
        options.shaperOptions.fontName = font.family;
        options.shaperOptions.fontStyle = font.style;
        options.shaperOptions.fontSize = font.size;
        options.fallbackOptions = font.collection->fallbackOptions(options.shaperOptions);
        auto shaped = font.runtime->shapeParagraph(InlineItem::textRun(text.empty() ? " " : text, {0, static_cast<int>(text.empty() ? 1 : text.size())}), options);
        if (!shaped.ready) throw std::runtime_error("portable font cannot measure text");
        double width = 0, ascent = 0, descent = 0;
        for (const auto& run : shaped.runs) {
            const auto& glyphs = run.shapingResult().shapedRun;
            width += glyphs.advanceX;
            ascent = std::max(ascent, glyphs.verticalMetrics.ascent);
            descent = std::max(descent, glyphs.verticalMetrics.descent + glyphs.verticalMetrics.leading);
        }
        bounds = std::make_shared<PortableBounds>(text.empty() ? 0 : width, ascent, descent);
    }
    std::shared_ptr<Rectangle2D> getBounds() override { return bounds; }
private:
    std::shared_ptr<PortableBounds> bounds;
};

class PortableFontFactory final : public FontFactory {
public:
    std::shared_ptr<Font> createFont(const std::string& name, int style, int size) override {
        if (!activeFonts || size <= 0) throw std::runtime_error("portable font scope is missing");
        // Core defaults include platform aliases such as serif and monospace.
        // A host may register those aliases; otherwise use its explicit primary asset.
        PlatformFontBridgeRequest request;
        request.familyName = name;
        request.fontStyle = style;
        const auto font = activeFonts->resolveFont(request);
        return std::make_shared<PortableFont>(activeFonts, font.isValid() ? name : activeFonts->primaryFamily(), style, size);
    }
    std::shared_ptr<TextLayout> createTextLayout(const std::string& text, const std::shared_ptr<Font>& font) override {
        const auto portable = std::dynamic_pointer_cast<PortableFont>(font);
        if (!portable) throw std::invalid_argument("font belongs to another adapter");
        return std::make_shared<PortableTextLayout>(text, *portable);
    }
};

class PortableGraphicsFactory final : public GraphicsFactory {
public:
    bool prepareRasterImage(const std::shared_ptr<const CustomElementRasterImage>& image) override { return bool(image); }
    std::shared_ptr<Color> createColor(int r, int g, int b) override { return createColor(r, g, b, 255); }
    std::shared_ptr<Color> createColor(int r, int g, int b, int a) override {
        const auto byte = [](int value) { return static_cast<uint32_t>(std::max(0, std::min(255, value))); };
        return std::make_shared<PortableColor>((byte(a) << 24) | (byte(r) << 16) | (byte(g) << 8) | byte(b));
    }
};

class PortableFactoryProvider final : public FactoryProvider {
public:
    std::shared_ptr<FontFactory> getFontFactory() override {
        static const auto factory = std::make_shared<PortableFontFactory>();
        return factory;
    }
    std::shared_ptr<GraphicsFactory> getGraphicsFactory() override {
        static const auto factory = std::make_shared<PortableGraphicsFactory>();
        return factory;
    }
private:
    std::shared_ptr<FontFactory> createFontFactory() override { return getFontFactory(); }
    std::shared_ptr<GraphicsFactory> createGraphicsFactory() override { return getGraphicsFactory(); }
};
} // namespace

std::vector<GlyphRunPaintRequest> shapePortableText(const std::string& text,
    const std::shared_ptr<Font>& font, double x, double baseline, std::string* failure) {
    const auto portable = std::dynamic_pointer_cast<PortableFont>(font);
    if (!portable) throw std::invalid_argument("font belongs to another adapter");
    FontFallbackRuntimeOptions options;
    options.platform = PlatformFontBridgeKind::PortableFontData;
    options.fontGeneration = portable->collection->generation();
    options.allowFallbackShaper = false; options.requireRealShaping = true;
    options.shaperOptions.fontName = portable->family;
    options.shaperOptions.fontStyle = portable->style;
    options.shaperOptions.fontSize = portable->size;
    options.fallbackOptions = portable->collection->fallbackOptions(options.shaperOptions);
    auto shaped = portable->runtime->shapeParagraph(InlineItem::textRun(text, {0, static_cast<int>(text.size())}), options);
    if (!shaped.ready) {
        if (failure) for (const auto& issue : shaped.issues) *failure += issue + "; ";
        return {};
    }
    std::vector<GlyphRunPaintRequest> result;
    result.reserve(shaped.runs.size());
    for (const auto& run : shaped.runs) {
        auto actual = options.shaperOptions;
        actual.fontName = run.font.familyName;
        const auto& glyphs = run.shapingResult().shapedRun;
        auto contract = std::make_shared<GlyphRunPaintContract>(GlyphRunPaintContract::build(glyphs, actual, x, baseline));
        GlyphRunPaintRequest paint;
        paint.run = std::move(contract);
        paint.stableFontId = run.stableFontId();
        paint.fontGeneration = options.fontGeneration;
        result.push_back(std::move(paint));
        x += glyphs.advanceX;
    }
    return result;
}

PortablePlatformScope::PortablePlatformScope(std::shared_ptr<const PortableFontCollection> fonts)
    : previous_(std::move(activeFonts)) { activeFonts = std::move(fonts); }
PortablePlatformScope::~PortablePlatformScope() { activeFonts = std::move(previous_); }
bool PortableColor::equals(const Color& other) const noexcept {
    const auto* value = dynamic_cast<const PortableColor*>(&other);
    return value && value->argb == argb;
}
std::shared_ptr<FactoryProvider> FactoryProvider::getInstance() {
    static const auto provider = std::make_shared<PortableFactoryProvider>();
    return provider;
}
} // namespace md
