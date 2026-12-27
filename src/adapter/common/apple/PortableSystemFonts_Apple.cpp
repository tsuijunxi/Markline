//
//  PortableSystemFonts_Apple.cpp
//  Markline
//
//  Created by tsuijunxi on 12/23/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "PortableFontCollection.h"
#include "HarfBuzz.h"
#include "Font.h"
#include <CoreText/CoreText.h>
#include <ImageIO/ImageIO.h>
#include <cmath>
#include <type_traits>
#include <algorithm>
#include <map>
#include <mutex>
#include <tuple>

namespace md {
namespace {
template<class T> using CFPtr = std::unique_ptr<typename std::remove_pointer<T>::type, void(*)(CFTypeRef)>;
std::string utf8(CFStringRef value) {
    if (!value) return {};
    std::string result(static_cast<size_t>(CFStringGetMaximumSizeForEncoding(CFStringGetLength(value), kCFStringEncodingUTF8)) + 1, 0);
    if (!CFStringGetCString(value, &result[0], result.size(), kCFStringEncodingUTF8)) return {};
    result.resize(std::char_traits<char>::length(result.c_str()));
    return result;
}
CFStringRef string(const std::string& value) {
    return CFStringCreateWithBytes(nullptr, reinterpret_cast<const UInt8*>(value.data()), value.size(), kCFStringEncodingUTF8, false);
}

class SystemFonts final {
public:
    CTFontRef create(const PlatformFontBridgeRequest& request) const {
        const auto& family = request.familyName;
        const CGFloat size = request.fontSize > 0 ? request.fontSize : 16;
        std::lock_guard<std::mutex> lock(descriptorMutex_);
        const auto descriptor = descriptors_.find(family);
        // A newly captured private fallback descriptor must not hit an earlier
        // name-only font entry. Descriptors are immutable after insertion.
        const auto key = std::make_tuple(family, request.fontStyle, request.fontSize,
                                        descriptor != descriptors_.end());
        const auto cached = nativeFonts_.find(key);
        if (cached != nativeFonts_.end())
            return static_cast<CTFontRef>(CFRetain(cached->second.get()));
        auto retainFont = [&](CTFontRef value) -> CTFontRef {
            if (!value) return nullptr;
            // Callers own a retain; eviction cannot invalidate active shaping
            // faces or work on another thread. Bound unusual size/name churn.
            std::shared_ptr<const void> owner(value, [](const void* p) { CFRelease(p); });
            if (nativeFonts_.size() >= 128) nativeFonts_.erase(nativeFonts_.begin());
            nativeFonts_.emplace(key, std::move(owner));
            return static_cast<CTFontRef>(CFRetain(value));
        };
        CTFontRef font = nullptr;
        if (descriptor != descriptors_.end())
            font = CTFontCreateWithFontDescriptor(static_cast<CTFontDescriptorRef>(descriptor->second.get()), size, nullptr);
        if (font) return retainFont(font);
        if (family.empty() || family == "System" || family == "SystemFallback" || family == "sans-serif") {
            font = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, size, nullptr);
        } else {
            const auto name = family == "monospace" ? "Menlo-Regular" : family == "SystemEmoji" ? "AppleColorEmoji" : family;
            CFPtr<CFStringRef> text(string(name), CFRelease);
            font = CTFontCreateWithName(text.get(), size, nullptr);
        }
        if (!font) return nullptr;
        CTFontSymbolicTraits traits = 0;
        if (request.fontStyle & Font::BOLD) traits |= kCTFontBoldTrait;
        if (request.fontStyle & Font::ITALIC) traits |= kCTFontItalicTrait;
        if (traits) {
            auto styled = CTFontCreateCopyWithSymbolicTraits(font, size, nullptr, traits, traits);
            if (styled) { CFRelease(font); font = styled; }
        }
        return retainFont(font);
    }

    HarfBuzzFontBlob load(const PlatformFontBridgeRequest& request) {
        const auto key = std::make_tuple(request.familyName, request.fontStyle, request.fontSize);
        std::lock_guard<std::mutex> lock(mutex_);
        auto existing = fonts_.find(key);
        if (existing != fonts_.end()) return existing->second;
        CFPtr<CTFontRef> font(create(request), CFRelease);
        if (!font) return {};
        HarfBuzzFontBlob blob;
        blob.familyName = request.familyName;
        auto traits = CTFontGetSymbolicTraits(font.get());
        blob.fontStyle = (traits & kCTFontBoldTrait ? Font::BOLD : 0) | (traits & kCTFontItalicTrait ? Font::ITALIC : 0);
        blob.unitsPerEm = CTFontGetUnitsPerEm(font.get());
        CFPtr<CFStringRef> name(CTFontCopyPostScriptName(font.get()), CFRelease);
        blob.fingerprint = "coretext:" + utf8(name.get()) + ":" + std::to_string(request.fontSize) + ":" + std::to_string(request.fontStyle);
        CFPtr<CFDictionaryRef> values(CTFontCopyVariation(font.get()), CFRelease);
        if (values && CFDictionaryGetCount(values.get())) {
            const auto count = static_cast<size_t>(CFDictionaryGetCount(values.get()));
            std::vector<const void*> keys(count), numbers(count);
            CFDictionaryGetKeysAndValues(values.get(), keys.data(), numbers.data());
            auto axes = std::make_shared<std::vector<FontVariationAxis>>();
            for (size_t i = 0; i < count; ++i) {
                int64_t tag = 0; double value = 0;
                CFNumberGetValue(static_cast<CFNumberRef>(keys[i]), kCFNumberSInt64Type, &tag);
                CFNumberGetValue(static_cast<CFNumberRef>(numbers[i]), kCFNumberDoubleType, &value);
                char label[] = {char(tag >> 24), char(tag >> 16), char(tag >> 8), char(tag), 0};
                axes->push_back({std::string(label, 4), value});
            }
            std::sort(axes->begin(), axes->end(), [](const FontVariationAxis& a, const FontVariationAxis& b) { return a.tag < b.tag; });
            blob.variations = std::move(axes);
        }
        std::shared_ptr<const void> native(font.release(), [](const void* p) { CFRelease(p); });
        blob.face = adapters::makeHarfBuzzFaceFromTables([native](uint32_t tag) -> std::shared_ptr<const FontData> {
            auto table = CTFontCopyTable(static_cast<CTFontRef>(native.get()), tag, kCTFontTableOptionNoOptions);
            if (!table) return {};
            std::shared_ptr<const void> owner(table, [](const void* p) { CFRelease(p); });
            return std::make_shared<const FontData>(std::move(owner), CFDataGetBytePtr(table), CFDataGetLength(table));
        }, blob.unitsPerEm, false);
        blob.applyFontTracking = false;
        if (!blob.isValid()) return {};
        fonts_.emplace(key, blob);
        return blob;
    }

    adapters::HarfBuzzGlyphDrawing drawing(const PlatformFontBridgeRequest& request, uint32_t glyph) {
        adapters::HarfBuzzGlyphDrawing result;
        if (glyph > UINT16_MAX) return result;
        CFPtr<CTFontRef> font(create(request), CFRelease);
        if (!font) return result;
        if (CTFontGetSymbolicTraits(font.get()) & kCTFontColorGlyphsTrait) {
            // Apple UI color tables may be unavailable through CTFontCopyTable.
            // Rasterize the retained glyph once; Flutter still composites the PNG.
            const CGGlyph nativeGlyph = static_cast<CGGlyph>(glyph);
            auto bounds = CTFontGetBoundingRectsForGlyphs(font.get(), kCTFontOrientationDefault, &nativeGlyph, nullptr, 1);
            const auto upem = CTFontGetUnitsPerEm(font.get());
            const double scale = upem / CTFontGetSize(font.get());
            result.outline.glyphId = glyph;
            result.outline.unitsPerEm = upem;
            result.outline.format = GlyphOutlineFormat::BitmapColor;
            if (CGRectIsEmpty(bounds)) {
                result.outline.ready = result.outline.formatSupported = result.ready = true;
                return result;
            }
            constexpr double density = 4;
            constexpr double padding = 1 / density;
            bounds = CGRectInset(bounds, -padding, -padding);
            const auto width = static_cast<size_t>(std::ceil(CGRectGetWidth(bounds) * density));
            const auto height = static_cast<size_t>(std::ceil(CGRectGetHeight(bounds) * density));
            if (!width || !height || width > 16384 || height > 16384 || width * height > 16777216) return result;
            CFPtr<CGColorSpaceRef> color(CGColorSpaceCreateWithName(kCGColorSpaceSRGB), CFRelease);
            CFPtr<CGContextRef> context(CGBitmapContextCreate(nullptr, width, height, 8, width * 4,
                color.get(), kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big), CFRelease);
            if (!context) return result;
            CGContextScaleCTM(context.get(), density, density);
            const CGPoint position = CGPointMake(-CGRectGetMinX(bounds), -CGRectGetMinY(bounds));
            CTFontDrawGlyphs(font.get(), &nativeGlyph, &position, 1, context.get());
            CFPtr<CGImageRef> image(CGBitmapContextCreateImage(context.get()), CFRelease);
            CFPtr<CFMutableDataRef> data(CFDataCreateMutable(nullptr, 0), CFRelease);
            CFPtr<CGImageDestinationRef> destination(CGImageDestinationCreateWithData(data.get(), CFSTR("public.png"), 1, nullptr), CFRelease);
            if (!image || !destination) return result;
            CGImageDestinationAddImage(destination.get(), image.get(), nullptr);
            if (!CGImageDestinationFinalize(destination.get())) return result;
            result.png.assign(CFDataGetBytePtr(data.get()), CFDataGetBytePtr(data.get()) + CFDataGetLength(data.get()));
            result.imageX = CGRectGetMinX(bounds) * scale;
            result.imageY = -(CGRectGetMinY(bounds) + height / density) * scale;
            result.imageWidth = width / density * scale;
            result.imageHeight = height / density * scale;
            result.outline.ready = result.outline.formatSupported = result.ready = true;
            return result;
        }
        // Some system UI faces expose shaping tables but not outline tables.
        // CoreText returns the exact native instance's contour, not reshaped text.
        CFPtr<CGPathRef> path(CTFontCreatePathForGlyph(font.get(), static_cast<CGGlyph>(glyph), nullptr), CFRelease);
        if (!path) {
            const CGGlyph nativeGlyph = static_cast<CGGlyph>(glyph);
            const auto bounds = CTFontGetBoundingRectsForGlyphs(font.get(), kCTFontOrientationDefault, &nativeGlyph, nullptr, 1);
            if (CGRectIsEmpty(bounds)) {
                result.outline.glyphId = glyph;
                result.outline.unitsPerEm = CTFontGetUnitsPerEm(font.get());
                result.outline.ready = result.outline.formatSupported = result.ready = true;
            }
            return result;
        }
        const auto upem = CTFontGetUnitsPerEm(font.get());
        const double scale = upem / CTFontGetSize(font.get());
        auto& outline = result.outline;
        outline.glyphId = glyph;
        outline.unitsPerEm = upem;
        outline.format = GlyphOutlineFormat::Cff;
        struct Context { std::vector<GlyphOutlineCommand>* commands; double scale; } context{&outline.commands, scale};
        CGPathApply(path.get(), &context, [](void* opaque, const CGPathElement* element) {
            auto& context = *static_cast<Context*>(opaque);
            GlyphOutlineCommand command;
            int count = 0;
            switch (element->type) {
                case kCGPathElementMoveToPoint: command.verb = GlyphOutlineVerb::MoveTo; count = 1; break;
                case kCGPathElementAddLineToPoint: command.verb = GlyphOutlineVerb::LineTo; count = 1; break;
                case kCGPathElementAddQuadCurveToPoint: command.verb = GlyphOutlineVerb::QuadTo; count = 2; break;
                case kCGPathElementAddCurveToPoint: command.verb = GlyphOutlineVerb::CubicTo; count = 3; break;
                case kCGPathElementCloseSubpath: command.verb = GlyphOutlineVerb::Close; break;
            }
            if (count > 0) { command.x1 = element->points[0].x * context.scale; command.y1 = element->points[0].y * context.scale; }
            if (count > 1) { command.x2 = element->points[1].x * context.scale; command.y2 = element->points[1].y * context.scale; }
            if (count > 2) { command.x3 = element->points[2].x * context.scale; command.y3 = element->points[2].y * context.scale; }
            context.commands->push_back(command);
        });
        const auto bounds = CGPathGetPathBoundingBox(path.get());
        result.imageX = CGRectGetMinX(bounds) * scale;
        result.imageY = -CGRectGetMaxY(bounds) * scale;
        result.imageWidth = CGRectGetWidth(bounds) * scale;
        result.imageHeight = CGRectGetHeight(bounds) * scale;
        outline.ready = outline.formatSupported = result.ready = true;
        return result;
    }

    PlatformFontCoverageResult coverage(const PlatformFontCoverageRequest& request) {
        PlatformFontCoverageResult result;
        result.request = request;
        const auto cp = request.codePoint;
        if (cp < 0 || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) return result;
        UniChar units[2]; CFIndex length = 1;
        if (cp <= 0xffff) units[0] = static_cast<UniChar>(cp);
        else { units[0] = 0xd800 + ((cp - 0x10000) >> 10); units[1] = 0xdc00 + ((cp - 0x10000) & 0x3ff); length = 2; }
        CFPtr<CTFontRef> base(create(request.font), CFRelease);
        if (!base) return result;
        auto covered = [&](CTFontRef font) {
            CGGlyph glyphs[2]{};
            CTFontGetGlyphsForCharacters(font, units, glyphs, length);
            return glyphs[0] || glyphs[1];
        };
        CTFontRef selected = base.get();
        CFPtr<CFStringRef> text(CFStringCreateWithCharacters(nullptr, units, length), CFRelease);
        CFPtr<CTFontRef> fallback(nullptr, CFRelease);
        if (!covered(selected)) {
            fallback.reset(CTFontCreateForString(base.get(), text.get(), CFRangeMake(0, length)));
            selected = fallback.get();
        }
        if (selected && covered(selected)) {
            CFPtr<CFStringRef> name(CTFontCopyPostScriptName(selected), CFRelease);
            result.covered = true;
            result.resolvedFamilyName = request.font.familyName;
            if (fallback) {
                // Private UI fallback names cannot be reopened by name. Keep the
                // actual descriptor, including its native instance attributes.
                result.resolvedFamilyName = utf8(name.get()) + ":" + std::to_string(request.font.fontStyle) + ":" + std::to_string(request.font.fontSize);
                std::lock_guard<std::mutex> lock(descriptorMutex_);
                if (!descriptors_.count(result.resolvedFamilyName)) {
                    auto descriptor = CTFontCopyFontDescriptor(selected);
                    descriptors_.emplace(result.resolvedFamilyName,
                        std::shared_ptr<const void>(descriptor, [](const void* p) { CFRelease(p); }));
                }
            }
        }
        return result;
    }
private:
    mutable std::mutex descriptorMutex_;
    std::map<std::string, std::shared_ptr<const void>> descriptors_;
    mutable std::map<std::tuple<std::string, int, int, bool>, std::shared_ptr<const void>> nativeFonts_;
    std::mutex mutex_;
    std::map<std::tuple<std::string, int, int>, HarfBuzzFontBlob> fonts_;
};
}

std::shared_ptr<const PortableFontCollection> PortableFontCollection::createSystem() {
    auto fonts = std::make_shared<SystemFonts>();
    return fromProviders([fonts](const PlatformFontBridgeRequest& request) { return fonts->load(request); },
        [fonts](const PlatformFontCoverageRequest& request) { return fonts->coverage(request); },
        [fonts](const PlatformFontBridgeRequest& request, uint32_t glyph) { return fonts->drawing(request, glyph); });
}
} // namespace md
