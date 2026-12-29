//
//  PlatformFontProvider_iOS.mm
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "PlatformFontProvider_iOS.h"
#include "CacheKeyFormatting.h"
#include "GenerationObserverRegistry.h"
#include "Font.h"
#include "ValueBridge.h"
#include "HarfBuzz.h"

#include <CoreText/CoreText.h>
#include <Foundation/Foundation.h>
#include <UIKit/UIKit.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

@interface MarklineSharedFontData : NSObject {
@public
    std::shared_ptr<const md::adapters::HarfBuzzFace> face;
    std::shared_ptr<const void> nativeFont;
    std::shared_ptr<const std::vector<double>> horizontalAdvances;
    std::shared_ptr<const std::vector<md::FontVariationAxis>> variations;
    std::string fingerprint;
}
@end

@implementation MarklineSharedFontData
@end

@interface MarklineResolvedFontDescriptor : NSObject {
@public
    CTFontDescriptorRef descriptor;
    // The descriptor can outlive its table face. Never pin the native font here.
    std::weak_ptr<const void> shapingFont;
}
@end

@implementation MarklineResolvedFontDescriptor
- (void)dealloc {
    if (descriptor) CFRelease(descriptor);
}
@end

namespace md {
namespace {

class CoreTextFontFaceData final {
public:
    static bool coversCodePoint(CTFontRef font, int32_t codePoint) {
        if (!font || codePoint < 0 || codePoint > 0x10FFFF) return false;
        const UTF32Char scalar = static_cast<UTF32Char>(codePoint);
        CFStringRef text = CFStringCreateWithBytes(kCFAllocatorDefault, reinterpret_cast<const UInt8 *>(&scalar), sizeof(scalar), kCFStringEncodingUTF32LE, false);
        if (!text) return false;
        const CFIndex length = CFStringGetLength(text);
        std::vector<UniChar> characters(static_cast<size_t>(length));
        std::vector<CGGlyph> glyphs(static_cast<size_t>(length));
        CFStringGetCharacters(text, CFRangeMake(0, length), characters.data());
        const bool covered = CTFontGetGlyphsForCharacters(font, characters.data(), glyphs.data(), length);
        CFRelease(text);
        return covered && std::any_of(glyphs.begin(), glyphs.end(), [](CGGlyph glyph) { return glyph != 0; });
    }

};

class PlatformFontRuntime final {
public:
    static PlatformFontRuntime& shared() {
        static PlatformFontRuntime* runtime = new PlatformFontRuntime();
        return *runtime;
    }

    void registerFamily(const std::string& familyName, const std::string& regularName, const std::string& semiBoldName, const std::string& boldName) {
        if (familyName.empty() || regularName.empty()) return;
        bool changed = false;
        {
            std::lock_guard<std::mutex> lock(registeredFontsMutex_);
            const auto found = registeredFonts_.find(familyName);
            changed = found == registeredFonts_.end() || found->second.regular != regularName || found->second.semiBold != semiBoldName ||
                found->second.bold != boldName;
            if (changed) {
                registeredFonts_[familyName] = {regularName, semiBoldName, boldName};
            }
        }
        if (changed) rolloverFontCatalog();
    }

    HarfBuzzFontBlob loadBlob(const PlatformFontBridgeRequest& request) {
        HarfBuzzFontBlob blob;
        ResolvedFont resolved = resolveFont(request);
        NSString *key = fontDataCacheKey(request, resolved);
        // Publish only after the table face, axes and instance identity are ready.
        // Serialize this small font-data cache so concurrent first users share
        // one native instance; clear/rollover cannot race with publication.
        std::unique_lock<std::mutex> loadLock(fontDataLoadMutex_);
        MarklineSharedFontData *entry = [fontDataCache_ objectForKey:key];
        std::shared_ptr<const void> native;
        while (!entry) {
            // Creating a font can enter CoreText or the resolved-token registry.
            // Recheck after relocking so racing loads select the same owner.
            const uint64_t before = generation();
            loadLock.unlock();
            CTFontRef created = createFontInstance(request, resolved);
            if (!created) return blob;
            native.reset(created, [](const void* value) { CFRelease(value); });
            loadLock.lock();
            if (before == generation()) {
                entry = [fontDataCache_ objectForKey:key];
                break;
            }
            // A concurrent purge must not republish a font from the old catalog.
            resolved = resolveFont(request);
            key = fontDataCacheKey(request, resolved);
            entry = [fontDataCache_ objectForKey:key];
        }
        CTFontRef font = static_cast<CTFontRef>(entry ? entry->nativeFont.get() : native.get());
#if defined(DEBUG) && DEBUG
        if (entry) fontDiagnostics_.dataHit(); else fontDiagnostics_.dataMiss();
#endif
        if (!entry) {
            // The face retains the native font; every requested table separately owns
            // its CFData reference through the HarfBuzz blob destruction callback.
            auto face = adapters::makeHarfBuzzFaceFromTables([native](uint32_t tag) -> std::shared_ptr<const FontData> {
                CFDataRef table = CTFontCopyTable(static_cast<CTFontRef>(native.get()), tag, kCTFontTableOptionNoOptions);
                if (!table) return {};
                std::shared_ptr<const void> owner(table, [](const void* value) { CFRelease(value); });
                return std::make_shared<const FontData>(std::move(owner), CFDataGetBytePtr(table), static_cast<size_t>(CFDataGetLength(table)));
            }, CTFontGetUnitsPerEm(font), false);
            if (face) {
                entry = [[MarklineSharedFontData alloc] init];
                entry->face = std::move(face);
                entry->nativeFont = std::move(native);
#if defined(DEBUG) && DEBUG
                fontDiagnostics_.dataLoaded();
#endif
            }
        }
        if (entry && entry->face) {
            blob.familyName = request.familyName.empty() ? "System" : request.familyName;
            blob.fontStyle = request.fontStyle;
            blob.unitsPerEm = static_cast<int>(CTFontGetUnitsPerEm(font));
            blob.face = entry->face;
            blob.horizontalAdvances = entry->horizontalAdvances;
            blob.applyFontTracking = false; // Default UIKit text has no additional font tracking.
            if (entry->fingerprint.empty()) {
                CFDictionaryRef nativeAxes = CTFontCopyVariation(font);
                if (nativeAxes && CFDictionaryGetCount(nativeAxes) > 0) {
                    auto axes = std::make_shared<std::vector<FontVariationAxis>>();
                    NSDictionary *values = (__bridge NSDictionary *)nativeAxes;
                    for (NSNumber *key in values) {
                        const uint32_t tag = key.unsignedIntValue;
                        char name[] = {char(tag >> 24), char(tag >> 16), char(tag >> 8), char(tag), 0};
                        axes->push_back({std::string(name, 4), [values[key] doubleValue]});
                    }
                    std::sort(axes->begin(), axes->end(), [](const FontVariationAxis& a, const FontVariationAxis& b) { return a.tag < b.tag; });
                    entry->variations = std::move(axes);
                }
                if (nativeAxes) CFRelease(nativeAxes);
            }
            blob.variations = entry->variations;
            blob.fingerprint = entry->fingerprint;
            if (blob.fingerprint.empty() && (CTFontGetSymbolicTraits(font) & kCTFontColorGlyphsTrait) != 0) {
                const CFIndex count = CTFontGetGlyphCount(font);
                if (count > 0 && count <= std::numeric_limits<CGGlyph>::max()) {
                    std::vector<CGGlyph> glyphs(static_cast<size_t>(count));
                    std::vector<CGSize> advances(static_cast<size_t>(count));
                    for (size_t index = 0; index < glyphs.size(); ++index) glyphs[index] = static_cast<CGGlyph>(index);
                    CTFontGetAdvancesForGlyphs(font, kCTFontOrientationHorizontal, glyphs.data(), advances.data(), count);
                    auto widths = std::make_shared<std::vector<double>>();
                    widths->reserve(advances.size());
                    for (const CGSize& advance : advances) widths->push_back(advance.width);
                    blob.horizontalAdvances = std::move(widths);
                }
            }
            blob.faceIndex = 0;
            if (blob.fingerprint.empty()) {
                // Process-local identity is unique per retained native instance, even
                // after cache eviction or catalog rollover. It is not a persisted digest.
                static std::atomic<uint64_t> nextIdentity{1};
                blob.fingerprint = "coretext-instance:" + std::to_string(nextIdentity.fetch_add(1, std::memory_order_relaxed))
                    + ":generation:" + std::to_string(generation());
                entry->horizontalAdvances = blob.horizontalAdvances;
                entry->fingerprint = blob.fingerprint;
                const size_t cost = blob.byteSize() + (blob.horizontalAdvances ? blob.horizontalAdvances->size() * sizeof(double) : 0)
                    + (blob.variations ? blob.variations->size() * sizeof(FontVariationAxis) : 0);
                // Publish only after all shared metadata is initialized.
                [fontDataCache_ setObject:entry forKey:key cost:cost];
            }
            const HarfBuzzFontHandle handle = HarfBuzzFontHandle::prepare(PlatformFontBridge::harfBuzzRequest(request), blob);
            if (handle.valid()) retainShapingFont(handle.cacheKey, entry->nativeFont);
        }
        return blob;
    }

    PlatformFontCoverageResult coverage(const PlatformFontCoverageRequest& request) {
        PlatformFontCoverageResult result;
        result.request = request;
        NSString *key = fontCoverageCacheKey(request);
        NSString *cached = [fontCoverageCache_ objectForKey:key];
        if (cached) {
#if defined(DEBUG) && DEBUG
            fontDiagnostics_.coverageHit();
#endif
            result.covered = cached.length > 0;
            if (result.covered) {
                result.resolvedFamilyName = cached.UTF8String ? std::string(cached.UTF8String) : std::string();
            }
#if defined(DEBUG) && DEBUG
            if (!result.covered) result.diagnostic = "CoreText cached cmap miss";
            else result.diagnostic = "CoreText cached concrete font hit";
#endif
            return result;
        }

#if defined(DEBUG) && DEBUG
        fontDiagnostics_.coverageMiss();
#endif
        CTFontRef font = createFont(request.font);
        if (!font) {
#if defined(DEBUG) && DEBUG
            result.diagnostic = "CoreText font unavailable";
#endif
            return result;
        }
        if (request.codePoint >= 0 && request.codePoint <= 0x10FFFF) {
            const UTF32Char codePoint = static_cast<UTF32Char>(request.codePoint);
            result.covered = CoreTextFontFaceData::coversCodePoint(font, codePoint);
            if (result.covered) {
                result.resolvedFamilyName = request.font.familyName;
            }
            if (!result.covered) {
                CFStringRef text = CFStringCreateWithBytes(
                    kCFAllocatorDefault,
                    reinterpret_cast<const UInt8 *>(&codePoint),
                    sizeof(codePoint), kCFStringEncodingUTF32LE, false);
                if (text) {
                    CTFontRef fallback = CTFontCreateForString(font, text, CFRangeMake(0, CFStringGetLength(text)));
                    if (fallback) {
                        if (CoreTextFontFaceData::coversCodePoint(fallback, codePoint)) {
                            const std::string resolvedFamily = retainResolvedFont(fallback);
                            result.covered = !resolvedFamily.empty();
                            if (result.covered) result.resolvedFamilyName = resolvedFamily;
                        }
                        CFRelease(fallback);
                    }
                    CFRelease(text);
                }
            }
        }
#if defined(DEBUG) && DEBUG
        if (!result.covered) result.diagnostic = "CoreText cmap miss";
        else result.diagnostic = "CoreText concrete font resolved";
#endif
        NSString *resolvedName = result.resolvedFamilyName.empty() ? @"" : ValueBridge::string(result.resolvedFamilyName);
        [fontCoverageCache_ setObject:(resolvedName ?: @"") forKey:key];
#if defined(DEBUG) && DEBUG
        fontDiagnostics_.coverageEvaluated();
#endif
        CFRelease(font);
        return result;
    }

    CoreTextFontDataCacheStats cacheStats() const {
        CoreTextFontDataCacheStats stats;
#if defined(DEBUG) && DEBUG
        stats = fontDiagnostics_.snapshot();
#endif
        stats.maxEntries = kFontDataCacheMaxEntries;
        stats.maxBytes = kFontDataCacheMaxBytes;
        stats.maxCoverageEntries = kFontCoverageCacheMaxEntries;
        const GenerationObserverNotification last = generationObservers_.lastNotification();
        stats.lastRolloverGeneration = last.generation;
        stats.rolloverNotificationSequence = last.sequence;
        stats.rolloverObserverCount = last.observerCount;
        return stats;
    }

    void clearCache() {
        clearCaches(true);
        rolloverFontCatalog(false);
    }

    void purgeForMemoryPressure() {
        clearCaches(false);
        rolloverFontCatalog(false);
#if defined(DEBUG) && DEBUG
        fontDiagnostics_.memoryPurged();
#endif
    }

    uint64_t generation() const {
        return generation_.load(std::memory_order_acquire);
    }

    GenerationObserverNotification lastGenerationNotification() const {
        return generationObservers_.lastNotification();
    }

    FontGenerationObserverToken observeGeneration(FontGenerationObserver observer) {
        return generationObservers_.subscribe(std::move(observer));
    }

    void removeGenerationObserver(uint64_t observerId) {
        generationObservers_.remove(observerId);
    }

    std::shared_ptr<FontFallbackRuntime> fallbackRuntime() {
        std::lock_guard<std::mutex> lock(sharedRuntimeMutex_);
        if (!sharedRuntime_) {
            sharedRuntime_ = std::make_shared<FontFallbackRuntime>(
                [](const PlatformFontBridgeRequest& request) {
                    return shared().loadBlob(request);
                },
                [](const PlatformFontCoverageRequest& request) {
                    return shared().coverage(request);
                }, FontCoveragePolicy::LoadedFaceThenProvider);
        }
        return sharedRuntime_;
    }

    CTFontRef createFont(const PlatformFontBridgeRequest& request) const {
        return createFontInstance(request, resolveFont(request));
    }

    CTFontRef createShapingFont(const std::string& stableFontId, CGFloat size, uint64_t fontGeneration) const {
        if (stableFontId.empty() || fontGeneration != generation()) return nullptr;
        NSString *key = ValueBridge::string(stableFontId);
        if (key.length == 0) return nullptr;
        MarklineResolvedFontDescriptor *entry;
        {
            std::lock_guard<std::mutex> lock(shapingFontsMutex_);
            entry = [shapingFontDescriptors_ objectForKey:key];
        }
        if (!entry || !entry->descriptor) return nullptr;
        // ARC holds the immutable descriptor while we resolve outside the lock.
        const auto owner = entry->shapingFont.lock();
        CTFontRef shared = static_cast<CTFontRef>(owner.get());
        CTFontRef font = shared && CTFontGetSize(shared) == size
            ? static_cast<CTFontRef>(CFRetain(shared))
            : CTFontCreateWithFontDescriptor(entry->descriptor, size, nullptr);
        if (font && fontGeneration != generation()) {
            CFRelease(font);
            return nullptr;
        }
        return font;
    }

private:
    static constexpr size_t kFontDataCacheMaxEntries = 16;
    static constexpr size_t kFontDataCacheMaxBytes = 128 * 1024 * 1024;
    static constexpr size_t kFontCoverageCacheMaxEntries = 16384;

    struct RegisteredFont {
        std::string regular;
        std::string semiBold;
        std::string bold;
    };

    struct ResolvedFont {
        std::string name;
        bool hasBoldFace = false;
    };

    CTFontRef createFontInstance(const PlatformFontBridgeRequest& request, const ResolvedFont& resolved) const {
        const CGFloat size = static_cast<CGFloat>(request.fontSize > 0 ? request.fontSize : 14);
        if (request.familyName.rfind("CoreTextResolved/", 0) == 0) {
            // A cleared concrete-font token is stale. Never resolve its opaque
            // name through CoreText's generic unknown-name fallback.
            return createRetainedResolvedFont(request.familyName, size);
        }
        CTFontRef base = nullptr;
        if (resolved.name == "SystemEmoji") {
            base = createSystemEmojiFont(size);
        } else if (resolved.name.empty() || resolved.name == "System" || resolved.name == "SystemFallback") {
            base = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, size, nullptr);
        } else {
            NSString *name = resolved.name == "Apple Color Emoji" ? @"AppleColorEmoji"
                : resolved.name == "Menlo" ? @"Menlo-Regular" : ValueBridge::string(resolved.name);
            base = CTFontCreateWithName((__bridge CFStringRef)name, size, nullptr);
        }
        if (!base) return nullptr;
        if (resolved.name == "SystemEmoji") return base;

        CTFontRef styledBase = base;
        if ((request.fontStyle & Font::BOLD) != 0 && !resolved.hasBoldFace) {
            CTFontRef bold = CTFontCreateCopyWithSymbolicTraits(styledBase, size, nullptr, kCTFontBoldTrait, kCTFontBoldTrait);
            if (bold) {
                CFRelease(styledBase);
                styledBase = bold;
            }
        }
        if ((request.fontStyle & Font::ITALIC) == 0) return styledBase;

        CTFontRef italic = CTFontCreateCopyWithSymbolicTraits(styledBase, size, nullptr, kCTFontItalicTrait, kCTFontItalicTrait);
        if (!italic) italic = syntheticOblique(styledBase, size);
        if (!italic) return styledBase;
        CFRelease(styledBase);
        return italic;
    }

    static CTFontRef syntheticOblique(CTFontRef font, CGFloat size) {
        if (!font) return nullptr;
        CGAffineTransform matrix = CTFontGetMatrix(font);
        const CGAffineTransform shear = CGAffineTransformMake(1.0, 0.0, std::tan(12.0 * 3.14159265358979323846 / 180.0), 1.0, 0.0, 0.0);
        matrix = CGAffineTransformConcat(matrix, shear);
        return CTFontCreateCopyWithAttributes(font, size, &matrix, nullptr);
    }

    static CTFontRef createSystemEmojiFont(CGFloat size) {
        CTFontRef system = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, size, nullptr);
        if (!system) return nullptr;
        const UniChar sample[] = {0xD83D, 0xDE00};
        CFStringRef text = CFStringCreateWithCharacters(kCFAllocatorDefault, sample, 2);
        CTFontRef emoji = text ? CTFontCreateForString(system, text, CFRangeMake(0, 2)) : nullptr;
        if (text) CFRelease(text);
        CFRelease(system);
        return emoji;
    }

    PlatformFontRuntime() {
        fontDataCache_ = [[NSCache alloc] init];
        fontDataCache_.countLimit = kFontDataCacheMaxEntries;
        fontDataCache_.totalCostLimit = kFontDataCacheMaxBytes;
        fontDataCache_.name = @"com.tsuijunxi.markline.coretext-font-data";

        fontCoverageCache_ = [[NSCache alloc] init];
        fontCoverageCache_.countLimit = kFontCoverageCacheMaxEntries;
        fontCoverageCache_.name = @"com.tsuijunxi.markline.coretext-font-coverage";

        resolvedFontDescriptors_ = [[NSMutableDictionary alloc] init];
        shapingFontDescriptors_ = [[NSMutableDictionary alloc] init];

        memoryPressureObserver_ = [NSNotificationCenter.defaultCenter addObserverForName:UIApplicationDidReceiveMemoryWarningNotification
                        object:nil
                         queue:nil
                    usingBlock:^(__unused NSNotification *notification) {
                        PlatformFontRuntime::shared().purgeForMemoryPressure();
                    }];
    }

    ResolvedFont resolveFont(const PlatformFontBridgeRequest& request) const {
        std::lock_guard<std::mutex> lock(registeredFontsMutex_);
        const auto found = registeredFonts_.find(request.familyName);
        if (found == registeredFonts_.end()) return {request.familyName == "monospace" ? "Menlo" : request.familyName, false};
        if ((request.fontStyle & Font::BOLD) == 0) {
            return {found->second.regular, false};
        }
        const std::string& boldName = !found->second.semiBold.empty() ? found->second.semiBold : found->second.bold;
        return {boldName.empty() ? found->second.regular : boldName, !boldName.empty()};
    }

    NSString *fontDataCacheKey(const PlatformFontBridgeRequest& request) const {
        return fontDataCacheKey(request, resolveFont(request));
    }

    NSString *fontDataCacheKey(const PlatformFontBridgeRequest& request, const ResolvedFont& resolved) const {
        const std::string& name = resolved.name;
        const char *family = name.empty() ? "System" : name.c_str();
        if (name == "Apple Color Emoji") family = "AppleColorEmoji";
        // CoreText may export size-dependent tables for the same font face.
        return [NSString stringWithFormat:@"%s|style=%d|size=%d", family, request.fontStyle, request.fontSize];
    }

    NSString *fontCoverageCacheKey(const PlatformFontCoverageRequest& request) const {
        return [NSString stringWithFormat:@"%@|generation=%llu|cp=%d", fontDataCacheKey(request.font),
                static_cast<unsigned long long>(request.font.fontGeneration), request.codePoint];
    }

    static std::string utf8String(CFStringRef value) {
        if (!value) return {};
        const CFIndex length = CFStringGetMaximumSizeForEncoding(CFStringGetLength(value), kCFStringEncodingUTF8) + 1;
        std::vector<char> buffer(static_cast<size_t>(std::max<CFIndex>(1, length)));
        const bool converted = CFStringGetCString(value, buffer.data(), length, kCFStringEncodingUTF8);
        return converted ? std::string(buffer.data()) : std::string();
    }

    static std::string postScriptName(CTFontRef font) {
        if (!font) return {};
        CFStringRef value = CTFontCopyPostScriptName(font);
        const std::string result = utf8String(value);
        if (value) CFRelease(value);
        return result;
    }

    static std::string resolvedFontIdentity(CTFontRef font) {
        std::string identity;
        cachekey::appendField(identity, postScriptName(font));
        CFTypeRef attribute = CTFontCopyAttribute(font, kCTFontURLAttribute);
        if (attribute && CFGetTypeID(attribute) == CFURLGetTypeID()) {
            const std::string url = utf8String(CFURLGetString(static_cast<CFURLRef>(attribute)));
            if (!url.empty()) {
                identity.append("|url=");
                cachekey::appendField(identity, url);
            }
        }
        if (attribute) CFRelease(attribute);

        uint64_t hash = 1469598103934665603ull;
        for (unsigned char byte : identity) {
            hash ^= static_cast<uint64_t>(byte);
            hash *= 1099511628211ull;
        }
        std::string token;
        token.reserve(16);
        cachekey::appendHex(token, hash, 16);
        return token;
    }

    std::string retainResolvedFont(CTFontRef font) {
        const std::string name = postScriptName(font);
        if (name.empty()) return {};
        const std::string token = "CoreTextResolved/" + name + "/" + resolvedFontIdentity(font);
        NSString *key = ValueBridge::string(token);
        if (key.length == 0) return {};

        std::lock_guard<std::mutex> lock(resolvedFontsMutex_);
        if (![resolvedFontDescriptors_ objectForKey:key]) {
            MarklineResolvedFontDescriptor *entry = [[MarklineResolvedFontDescriptor alloc] init];
            entry->descriptor = CTFontCopyFontDescriptor(font);
            if (!entry->descriptor) return {};
            [resolvedFontDescriptors_ setObject:entry forKey:key];
        }
        return token;
    }

    CTFontRef createRetainedResolvedFont(const std::string& token, CGFloat size) const {
        if (token.rfind("CoreTextResolved/", 0) != 0) return nullptr;
        NSString *key = ValueBridge::string(token);
        if (key.length == 0) return nullptr;

        CTFontDescriptorRef descriptor = nullptr;
        {
            std::lock_guard<std::mutex> lock(resolvedFontsMutex_);
            MarklineResolvedFontDescriptor *entry = [resolvedFontDescriptors_ objectForKey:key];
            if (entry && entry->descriptor) {
                descriptor = static_cast<CTFontDescriptorRef>(CFRetain(entry->descriptor));
            }
        }
        if (!descriptor) return nullptr;
        CTFontRef font = CTFontCreateWithFontDescriptor(descriptor, size, nullptr);
        CFRelease(descriptor);
        return font;
    }

    void retainShapingFont(const std::string& stableFontId, const std::shared_ptr<const void>& native) {
        CTFontRef font = static_cast<CTFontRef>(native.get());
        if (stableFontId.empty() || !font) return;
        NSString *key = ValueBridge::string(stableFontId);
        if (!key) return;
        std::lock_guard<std::mutex> lock(shapingFontsMutex_);
        if ([shapingFontDescriptors_ objectForKey:key]) return;
        MarklineResolvedFontDescriptor *entry = [[MarklineResolvedFontDescriptor alloc] init];
        entry->descriptor = CTFontCopyFontDescriptor(font);
        entry->shapingFont = native;
        if (entry->descriptor) [shapingFontDescriptors_ setObject:entry forKey:key];
    }

    void rolloverFontCatalog(bool clearProviderCaches = true) {
        if (clearProviderCaches) clearCaches(false);
        const uint64_t next = generation_.fetch_add(1, std::memory_order_acq_rel) + 1;
        generationObservers_.notify(next);
        std::lock_guard<std::mutex> lock(sharedRuntimeMutex_);
        if (sharedRuntime_) sharedRuntime_->clearCaches();
    }

    void clearCaches(bool resetPurgeCount) {
        std::lock_guard<std::mutex> loadLock(fontDataLoadMutex_);
        [fontDataCache_ removeAllObjects];
        [fontCoverageCache_ removeAllObjects];
        {
            std::lock_guard<std::mutex> lock(resolvedFontsMutex_);
            [resolvedFontDescriptors_ removeAllObjects];
        }
        {
            std::lock_guard<std::mutex> lock(shapingFontsMutex_);
            [shapingFontDescriptors_ removeAllObjects];
        }
#if defined(DEBUG) && DEBUG
        fontDiagnostics_.clear(resetPurgeCount);
#else
        (void)resetPurgeCount;
#endif
    }

    std::mutex fontDataLoadMutex_;
    NSCache<NSString *, MarklineSharedFontData *> *fontDataCache_;
    NSCache<NSString *, NSString *> *fontCoverageCache_;
    NSMutableDictionary<NSString *, MarklineResolvedFontDescriptor *> *resolvedFontDescriptors_;
    NSMutableDictionary<NSString *, MarklineResolvedFontDescriptor *> *shapingFontDescriptors_;
    id memoryPressureObserver_;
    mutable std::mutex resolvedFontsMutex_;
    mutable std::mutex shapingFontsMutex_;
    mutable std::mutex registeredFontsMutex_;
    std::map<std::string, RegisteredFont> registeredFonts_;
    std::mutex sharedRuntimeMutex_;
    std::shared_ptr<FontFallbackRuntime> sharedRuntime_;
    GenerationObserverRegistry generationObservers_;
#if defined(DEBUG) && DEBUG
    FontCacheDiagnostics fontDiagnostics_;
#endif
    std::atomic<uint64_t> generation_{1};
};

constexpr size_t PlatformFontRuntime::kFontDataCacheMaxEntries;
constexpr size_t PlatformFontRuntime::kFontDataCacheMaxBytes;
constexpr size_t PlatformFontRuntime::kFontCoverageCacheMaxEntries;

}

void PlatformFontProvider::registerFamily(const std::string& familyName, const std::string& regularName, const std::string& semiBoldName,
                                             const std::string& boldName) {
    PlatformFontRuntime::shared().registerFamily(familyName, regularName, semiBoldName, boldName);
}

CTFontRef PlatformFontProvider::createFont(const std::string& familyName, int fontStyle, int fontSize) {
    PlatformFontBridgeRequest request;
    request.kind = PlatformFontBridgeKind::IOSCoreText;
    request.familyName = familyName;
    request.fontStyle = fontStyle;
    request.fontSize = fontSize;
    return PlatformFontRuntime::shared().createFont(request);
}

PlatformFontBlobProvider PlatformFontProvider::blobProvider() {
    return [](const PlatformFontBridgeRequest& request) {
        return PlatformFontRuntime::shared().loadBlob(request);
    };
}

bool PlatformFontProvider::prewarmFonts(const std::string& characters, const FontFallbackOptions& options) {
    if (characters.empty()) return false;
    const uint64_t generation = currentGeneration();
    const auto resolved = FontFallbackResolverResult::resolvePlan(characters, options, coverageProvider());
    if (resolved.missingGlyphCount != 0 || resolved.plan.runs.empty()) return false;
    std::vector<FontFallbackCandidate> fonts{options.primaryFont};
    for (const auto& run : resolved.plan.runs) {
        const auto duplicate = std::find_if(fonts.begin(), fonts.end(), [&](const FontFallbackCandidate& font) {
            return font.familyName == run.font.familyName && font.fontStyle == run.font.fontStyle && font.fontSize == run.font.fontSize;
        });
        if (duplicate == fonts.end()) fonts.push_back(run.font);
    }
    for (const auto& font : fonts) {
        PlatformFontBridgeRequest request;
        request.kind = PlatformFontBridgeKind::IOSCoreText;
        request.familyName = font.familyName;
        request.fontStyle = font.fontStyle;
        request.fontSize = font.fontSize;
        request.fontGeneration = generation;
        const auto blob = PlatformFontRuntime::shared().loadBlob(request);
        if (!blob.isValid() || blob.fingerprint.empty()) return false;
    }
    return generation == currentGeneration();
}

CoreTextFontDataCacheStats PlatformFontProvider::cacheStats() {
    return PlatformFontRuntime::shared().cacheStats();
}

void PlatformFontProvider::clearCache() {
    PlatformFontRuntime::shared().clearCache();
}

uint64_t PlatformFontProvider::currentGeneration() {
    return PlatformFontRuntime::shared().generation();
}

GenerationObserverNotification PlatformFontProvider::lastGenerationNotification() {
    return PlatformFontRuntime::shared().lastGenerationNotification();
}

FontGenerationObserverToken PlatformFontProvider::observeGeneration(FontGenerationObserver observer) {
    return PlatformFontRuntime::shared().observeGeneration(std::move(observer));
}

void PlatformFontProvider::removeGenerationObserver(uint64_t observerId) {
    PlatformFontRuntime::shared().removeGenerationObserver(observerId);
}

void PlatformFontProvider::purgeCachesForMemoryPressure() {
    PlatformFontRuntime::shared().purgeForMemoryPressure();
}

PlatformFontCoverageProvider PlatformFontProvider::coverageProvider() {
    return [](const PlatformFontCoverageRequest& request) {
        return PlatformFontRuntime::shared().coverage(request);
    };
}

std::shared_ptr<FontFallbackRuntime> PlatformFontProvider::sharedFallbackRuntime() {
    return PlatformFontRuntime::shared().fallbackRuntime();
}

GlyphFontCreateResolver PlatformFontProvider::glyphFontResolver() {
    return [](const std::string& stableFontId, int fontSize, uint64_t fontGeneration) {
        ResolvedGlyphFont result;
        result.font = PlatformFontRuntime::shared().createShapingFont(stableFontId, static_cast<CGFloat>(fontSize), fontGeneration);
        if (result.font) {
            result.stableFontId = stableFontId;
            result.fontGeneration = fontGeneration;
        }
        return result;
    };
}

}
