//
//  PlatformFontProvider_iOS.mm
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "PlatformFontProvider_iOS.h"
#include "DiagnosticTimer.h"
#include "GenerationObserverRegistry.h"
#include "Font.h"
#include "HarfBuzz.h"

#include <CoreText/CoreText.h>
#include <Foundation/Foundation.h>
#include <UIKit/UIKit.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <vector>

@interface MarklineSharedFontData : NSObject {
@public
    std::shared_ptr<const std::vector<uint8_t>> bytes;
    std::shared_ptr<const std::vector<double>> horizontalAdvances;
    std::string fingerprint;
}
@end

@implementation MarklineSharedFontData
@end

@interface MarklineResolvedFontDescriptor : NSObject {
@public
    CTFontDescriptorRef descriptor;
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
    static std::shared_ptr<const std::vector<uint8_t>> extract(CTFontRef font) {
        if (!font) return nullptr;
        CFArrayRef availableTables = CTFontCopyAvailableTables(font, kCTFontTableOptionNoOptions);
        if (!availableTables) return nullptr;

        std::vector<Table> tables;
        const CFIndex count = CFArrayGetCount(availableTables);
        tables.reserve(static_cast<size_t>(std::max<CFIndex>(0, count)));
        for (CFIndex index = 0; index < count; ++index) {
            const auto tag = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(CFArrayGetValueAtIndex(availableTables, index)));
            if (!isShapingTable(tag)) continue;
            CFDataRef data = CTFontCopyTable(font, tag, kCTFontTableOptionNoOptions);
            if (!data || CFDataGetLength(data) <= 0) {
                if (data) CFRelease(data);
                continue;
            }
            Table table;
            table.tag = tag;
            const auto *begin = reinterpret_cast<const uint8_t *>(CFDataGetBytePtr(data));
            table.bytes.assign(begin, begin + CFDataGetLength(data));
            if (tag == makeTag('h', 'e', 'a', 'd') && table.bytes.size() >= 12) {
                std::fill(table.bytes.begin() + 8, table.bytes.begin() + 12, 0);
            }
            CFRelease(data);
            tables.push_back(std::move(table));
        }
        CFRelease(availableTables);
        if (tables.empty() || tables.size() > std::numeric_limits<uint16_t>::max()) return nullptr;

        std::sort(tables.begin(), tables.end(), [](const Table& lhs, const Table& rhs) { return lhs.tag < rhs.tag; });
        const uint16_t tableCount = static_cast<uint16_t>(tables.size());
        size_t cursor = 12 + tables.size() * 16;
        for (Table& table : tables) {
            table.offset = static_cast<uint32_t>(cursor);
            table.checksum = checksum(table.bytes.data(), table.bytes.size());
            cursor += alignedSize(table.bytes.size());
        }
        if (cursor > std::numeric_limits<uint32_t>::max()) return nullptr;

        auto result = std::make_shared<std::vector<uint8_t>>(cursor, 0);
        const bool isCff = hasTable(tables, makeTag('C', 'F', 'F', ' ')) || hasTable(tables, makeTag('C', 'F', 'F', '2'));
        writeU32(*result, 0, isCff ? makeTag('O', 'T', 'T', 'O') : 0x00010000u);
        writeU16(*result, 4, tableCount);
        uint16_t powerOfTwo = 1;
        uint16_t entrySelector = 0;
        while (static_cast<uint32_t>(powerOfTwo) * 2u <= tableCount) {
            powerOfTwo = static_cast<uint16_t>(powerOfTwo * 2u);
            ++entrySelector;
        }
        const uint16_t searchRange = static_cast<uint16_t>(powerOfTwo * 16u);
        writeU16(*result, 6, searchRange);
        writeU16(*result, 8, entrySelector);
        writeU16(*result, 10, static_cast<uint16_t>(tableCount * 16u - searchRange));

        size_t recordOffset = 12;
        size_t headOffset = 0;
        for (const Table& table : tables) {
            writeU32(*result, recordOffset, table.tag);
            writeU32(*result, recordOffset + 4, table.checksum);
            writeU32(*result, recordOffset + 8, table.offset);
            writeU32(*result, recordOffset + 12, static_cast<uint32_t>(table.bytes.size()));
            std::copy(table.bytes.begin(), table.bytes.end(), result->begin() + table.offset);
            if (table.tag == makeTag('h', 'e', 'a', 'd')) headOffset = table.offset;
            recordOffset += 16;
        }
        if (headOffset > 0 && headOffset + 12 <= result->size()) {
            const uint32_t adjustment = 0xB1B0AFBAu - checksum(result->data(), result->size());
            writeU32(*result, headOffset + 8, adjustment);
        }
        return result;
    }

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

private:
    struct Table {
        uint32_t tag = 0;
        uint32_t checksum = 0;
        uint32_t offset = 0;
        std::vector<uint8_t> bytes;
    };

    static constexpr uint32_t makeTag(char a, char b, char c, char d) {
        return (static_cast<uint32_t>(static_cast<uint8_t>(a)) << 24) | (static_cast<uint32_t>(static_cast<uint8_t>(b)) << 16) |
               (static_cast<uint32_t>(static_cast<uint8_t>(c)) << 8) | static_cast<uint32_t>(static_cast<uint8_t>(d));
    }

    static bool isShapingTable(uint32_t tag) {
        switch (tag) {
            case makeTag('c', 'm', 'a', 'p'):
            case makeTag('h', 'e', 'a', 'd'):
            case makeTag('h', 'h', 'e', 'a'):
            case makeTag('h', 'm', 't', 'x'):
            case makeTag('m', 'a', 'x', 'p'):
            case makeTag('O', 'S', '/', '2'):
            case makeTag('n', 'a', 'm', 'e'):
            case makeTag('p', 'o', 's', 't'):
            case makeTag('G', 'D', 'E', 'F'):
            case makeTag('G', 'P', 'O', 'S'):
            case makeTag('G', 'S', 'U', 'B'):
            case makeTag('B', 'A', 'S', 'E'):
            case makeTag('J', 'S', 'T', 'F'):
            case makeTag('k', 'e', 'r', 'n'):
            case makeTag('m', 'o', 'r', 't'):
            case makeTag('m', 'o', 'r', 'x'):
            case makeTag('k', 'e', 'r', 'x'):
            case makeTag('t', 'r', 'a', 'k'):
            case makeTag('a', 'n', 'k', 'r'):
            case makeTag('f', 'e', 'a', 't'):
            case makeTag('l', 'c', 'a', 'r'):
            case makeTag('o', 'p', 'b', 'd'):
            case makeTag('p', 'r', 'o', 'p'):
            case makeTag('f', 'v', 'a', 'r'):
            case makeTag('a', 'v', 'a', 'r'):
            case makeTag('S', 'T', 'A', 'T'):
            case makeTag('H', 'V', 'A', 'R'):
            case makeTag('V', 'V', 'A', 'R'):
            case makeTag('M', 'V', 'A', 'R'):
            case makeTag('g', 'v', 'a', 'r'):
            case makeTag('v', 'h', 'e', 'a'):
            case makeTag('v', 'm', 't', 'x'):
            case makeTag('V', 'O', 'R', 'G'):
            case makeTag('C', 'F', 'F', ' '):
            case makeTag('C', 'F', 'F', '2'):
                return true;
            default:
                return false;
        }
    }

    static size_t alignedSize(size_t size) { return (size + 3u) & ~size_t(3u); }

    static bool hasTable(const std::vector<Table>& tables, uint32_t tag) {
        return std::any_of(tables.begin(), tables.end(), [tag](const Table& table) { return table.tag == tag; });
    }

    static uint32_t checksum(const uint8_t *bytes, size_t size) {
        uint32_t value = 0;
        for (size_t offset = 0; offset < alignedSize(size); offset += 4) {
            uint32_t word = 0;
            for (size_t byte = 0; byte < 4; ++byte) {
                word <<= 8;
                if (offset + byte < size) word |= bytes[offset + byte];
            }
            value += word;
        }
        return value;
    }

    static void writeU16(std::vector<uint8_t>& bytes, size_t offset, uint16_t value) {
        bytes[offset] = static_cast<uint8_t>(value >> 8);
        bytes[offset + 1] = static_cast<uint8_t>(value);
    }

    static void writeU32(std::vector<uint8_t>& bytes, size_t offset, uint32_t value) {
        bytes[offset] = static_cast<uint8_t>(value >> 24);
        bytes[offset + 1] = static_cast<uint8_t>(value >> 16);
        bytes[offset + 2] = static_cast<uint8_t>(value >> 8);
        bytes[offset + 3] = static_cast<uint8_t>(value);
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
        CTFontRef font = createFont(request);
        if (!font) return blob;

        NSString *key = fontDataCacheKey(request);
        MarklineSharedFontData *entry = [fontDataCache_ objectForKey:key];
        if (entry) {
            MARKLINE_DIAGNOSTIC(fontDataCacheHits_.fetch_add(1, std::memory_order_relaxed));
        } else {
            MARKLINE_DIAGNOSTIC(fontDataCacheMisses_.fetch_add(1, std::memory_order_relaxed));
            const std::shared_ptr<const std::vector<uint8_t>> data = CoreTextFontFaceData::extract(font);
            if (data && !data->empty()) {
                entry = [[MarklineSharedFontData alloc] init];
                entry->bytes = data;
                MARKLINE_DIAGNOSTIC(fontDataCacheLoads_.fetch_add(1, std::memory_order_relaxed));
                MARKLINE_DIAGNOSTIC(fontDataCacheLoadedBytes_.fetch_add(data->size(), std::memory_order_relaxed));
            }
        }
        if (entry && entry->bytes && !entry->bytes->empty()) {
            blob.familyName = request.familyName.empty() ? "System" : request.familyName;
            blob.fontStyle = request.fontStyle;
            blob.unitsPerEm = static_cast<int>(CTFontGetUnitsPerEm(font));
            blob.sharedData = entry->bytes;
            blob.horizontalAdvances = entry->horizontalAdvances;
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
                blob.fingerprint = HarfBuzzShapingRequest::computeFontBlobFingerprint(blob);
                entry->horizontalAdvances = blob.horizontalAdvances;
                entry->fingerprint = blob.fingerprint;
                const size_t cost = blob.byteSize() + (blob.horizontalAdvances ? blob.horizontalAdvances->size() * sizeof(double) : 0);
                // Publish only after all shared metadata is initialized.
                [fontDataCache_ setObject:entry forKey:key cost:cost];
            }
            const HarfBuzzFontHandle handle = HarfBuzzFontHandle::prepare(PlatformFontBridge::harfBuzzRequest(request), blob);
            if (handle.valid()) retainShapingFont(handle.cacheKey, font);
        }
        CFRelease(font);
        return blob;
    }

    PlatformFontCoverageResult coverage(const PlatformFontCoverageRequest& request) {
        PlatformFontCoverageResult result;
        result.request = request;
        NSString *key = fontCoverageCacheKey(request);
        NSString *cached = [fontCoverageCache_ objectForKey:key];
        if (cached) {
            MARKLINE_DIAGNOSTIC(fontCoverageCacheHits_.fetch_add(1, std::memory_order_relaxed));
            result.covered = cached.length > 0;
            if (result.covered) {
                result.resolvedFamilyName = cached.UTF8String ? std::string(cached.UTF8String) : std::string();
            }
            result.diagnostic = result.covered ? "CoreText cached concrete font hit" : "CoreText cached cmap miss";
            return result;
        }

        MARKLINE_DIAGNOSTIC(fontCoverageCacheMisses_.fetch_add(1, std::memory_order_relaxed));
        CTFontRef font = createFont(request.font);
        if (!font) {
            result.diagnostic = "CoreText font unavailable";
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
        result.diagnostic = result.covered ? "CoreText concrete font resolved" : "CoreText cmap miss";
        NSString *resolvedName = result.resolvedFamilyName.empty() ? @"" : [NSString stringWithUTF8String:result.resolvedFamilyName.c_str()];
        [fontCoverageCache_ setObject:(resolvedName ?: @"") forKey:key];
        MARKLINE_DIAGNOSTIC(fontCoverageEvaluations_.fetch_add(1, std::memory_order_relaxed));
        CFRelease(font);
        return result;
    }

    CoreTextFontDataCacheStats cacheStats() const {
        CoreTextFontDataCacheStats stats;
        stats.hits = fontDataCacheHits_.load(std::memory_order_relaxed);
        stats.misses = fontDataCacheMisses_.load(std::memory_order_relaxed);
        stats.loads = fontDataCacheLoads_.load(std::memory_order_relaxed);
        stats.loadedBytes = fontDataCacheLoadedBytes_.load(std::memory_order_relaxed);
        stats.maxEntries = kFontDataCacheMaxEntries;
        stats.maxBytes = kFontDataCacheMaxBytes;
        stats.coverageHits = fontCoverageCacheHits_.load(std::memory_order_relaxed);
        stats.coverageMisses = fontCoverageCacheMisses_.load(std::memory_order_relaxed);
        stats.coverageEvaluations = fontCoverageEvaluations_.load(std::memory_order_relaxed);
        stats.maxCoverageEntries = kFontCoverageCacheMaxEntries;
        stats.memoryPressurePurges = memoryPressurePurges_.load(std::memory_order_relaxed);
        const GenerationObserverNotification last = generationObservers_.lastNotification();
        stats.lastRolloverGeneration = last.generation;
        stats.rolloverNotificationSequence = last.sequence;
        stats.rolloverObserverCount = last.observerCount;
        return stats;
    }

    void clearCache() { clearCaches(true); }

    void purgeForMemoryPressure() {
        clearCaches(false);
        rolloverFontCatalog(false);
        MARKLINE_DIAGNOSTIC(memoryPressurePurges_.fetch_add(1, std::memory_order_relaxed));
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
                });
        }
        return sharedRuntime_;
    }

    CTFontRef createFont(const PlatformFontBridgeRequest& request) const {
        const CGFloat size = static_cast<CGFloat>(request.fontSize > 0 ? request.fontSize : 14);
        if (CTFontRef resolved = createRetainedResolvedFont(request.familyName, size)) {
            return resolved;
        }
        const ResolvedFont resolved = resolveFont(request);
        CTFontRef base = nullptr;
        if (resolved.name == "SystemEmoji") {
            base = createSystemEmojiFont(size);
        } else if (resolved.name.empty() || resolved.name == "System" || resolved.name == "SystemFallback") {
            base = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, size, nullptr);
        } else {
            const char *canonicalName = resolved.name == "Apple Color Emoji" ? "AppleColorEmoji"
                : resolved.name == "Menlo" ? "Menlo-Regular" : resolved.name.c_str();
            NSString *name = [NSString stringWithUTF8String:canonicalName];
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

    CTFontRef createShapingFont(const std::string& stableFontId, CGFloat size, uint64_t fontGeneration) const {
        if (stableFontId.empty() || fontGeneration != generation()) return nullptr;
        NSString *key = [NSString stringWithUTF8String:stableFontId.c_str()];
        if (!key) return nullptr;
        CTFontDescriptorRef descriptor = nullptr;
        {
            std::lock_guard<std::mutex> lock(shapingFontsMutex_);
            MarklineResolvedFontDescriptor *entry = [shapingFontDescriptors_ objectForKey:key];
            if (entry && entry->descriptor) {
                descriptor = static_cast<CTFontDescriptorRef>(CFRetain(entry->descriptor));
            }
        }
        if (!descriptor) return nullptr;
        CTFontRef font = CTFontCreateWithFontDescriptor(descriptor, size, nullptr);
        CFRelease(descriptor);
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
        std::string name = resolveFont(request).name;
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
        std::string identity = postScriptName(font);
        CFTypeRef attribute = CTFontCopyAttribute(font, kCTFontURLAttribute);
        if (attribute && CFGetTypeID(attribute) == CFURLGetTypeID()) {
            const std::string url = utf8String(CFURLGetString(static_cast<CFURLRef>(attribute)));
            if (!url.empty()) identity += "|url=" + url;
        }
        if (attribute) CFRelease(attribute);

        uint64_t hash = 1469598103934665603ull;
        for (unsigned char byte : identity) {
            hash ^= static_cast<uint64_t>(byte);
            hash *= 1099511628211ull;
        }
        std::ostringstream out;
        out << std::hex << std::setw(16) << std::setfill('0') << hash;
        return out.str();
    }

    std::string retainResolvedFont(CTFontRef font) {
        const std::string name = postScriptName(font);
        if (name.empty()) return {};
        const std::string token = "CoreTextResolved/" + name + "/" + resolvedFontIdentity(font);
        NSString *key = [NSString stringWithUTF8String:token.c_str()];
        if (!key) return {};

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
        NSString *key = [NSString stringWithUTF8String:token.c_str()];
        if (!key) return nullptr;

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

    void retainShapingFont(const std::string& stableFontId, CTFontRef font) {
        if (stableFontId.empty() || !font) return;
        NSString *key = [NSString stringWithUTF8String:stableFontId.c_str()];
        if (!key) return;
        std::lock_guard<std::mutex> lock(shapingFontsMutex_);
        if ([shapingFontDescriptors_ objectForKey:key]) return;
        MarklineResolvedFontDescriptor *entry = [[MarklineResolvedFontDescriptor alloc] init];
        entry->descriptor = CTFontCopyFontDescriptor(font);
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
        fontDataCacheHits_.store(0, std::memory_order_relaxed);
        fontDataCacheMisses_.store(0, std::memory_order_relaxed);
        fontDataCacheLoads_.store(0, std::memory_order_relaxed);
        fontDataCacheLoadedBytes_.store(0, std::memory_order_relaxed);
        fontCoverageCacheHits_.store(0, std::memory_order_relaxed);
        fontCoverageCacheMisses_.store(0, std::memory_order_relaxed);
        fontCoverageEvaluations_.store(0, std::memory_order_relaxed);
        if (resetPurgeCount) {
            memoryPressurePurges_.store(0, std::memory_order_relaxed);
        }
    }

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
    std::atomic<size_t> fontDataCacheHits_{0};
    std::atomic<size_t> fontDataCacheMisses_{0};
    std::atomic<size_t> fontDataCacheLoads_{0};
    std::atomic<size_t> fontDataCacheLoadedBytes_{0};
    std::atomic<size_t> fontCoverageCacheHits_{0};
    std::atomic<size_t> fontCoverageCacheMisses_{0};
    std::atomic<size_t> fontCoverageEvaluations_{0};
    std::atomic<size_t> memoryPressurePurges_{0};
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

PlatformProviderMetadata PlatformFontProvider::metadata(const CoreTextFontBlobRequest& request) {
    PlatformProviderMetadata metadata = CoreTextFontBlobBridge::metadata(request);
    metadata.deviceIdentity = UIDevice.currentDevice.model.UTF8String ? UIDevice.currentDevice.model.UTF8String : "ios-unknown-device";
    metadata.fontCatalogFingerprint = "ios-font-catalog|generation=" + std::to_string(currentGeneration()) + "|font=" + metadata.fontEnvironmentId;
    metadata.fontCatalogSnapshotGeneration = currentGeneration();
    metadata.fontCatalogSnapshotDigest = "ios-font-catalog-snapshot|" + metadata.fontCatalogFingerprint;
    metadata.captureSource = "runtime-provider-capture:iOSPlatformFontProvider";
    metadata.capturedAtRuntime = !request.platformFontId.empty() && metadata.fontCatalogSnapshotGeneration == currentGeneration();
    return metadata;
}

PlatformFontBlobProvider PlatformFontProvider::blobProvider() {
    return [](const PlatformFontBridgeRequest& request) {
        return PlatformFontRuntime::shared().loadBlob(request);
    };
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
