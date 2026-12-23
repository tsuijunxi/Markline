//
//  PortableSystemFonts.cpp
//  Markline
//
//  Created by tsuijunxi on 12/23/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "PortableFontCollection.h"

#if defined(__ANDROID__)
#include "HarfBuzz.h"
#include "Font.h"
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <string>
#include <initializer_list>

namespace md {
namespace {
// Match the native Android adapter's system catalog. Map immutable files rather
// than copying whole CJK/emoji fonts through Dart and back into C++.
void addSystemFace(std::vector<HarfBuzzFontBlob>& fonts, const char* family,
    std::initializer_list<const char*> names, int style = Font::PLAIN) {
    for (const auto* name : names) {
        const auto path = std::string("/system/fonts/") + name;
        const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
        if (fd < 0) continue;
        struct stat info{};
        if (fstat(fd, &info) != 0 || info.st_size <= 0 || info.st_size > UINT32_MAX) { close(fd); continue; }
        const size_t size = static_cast<size_t>(info.st_size);
        void* bytes = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
        close(fd);
        if (bytes == MAP_FAILED) continue;
        auto owner = std::shared_ptr<const void>(bytes, [size](const void* p) { munmap(const_cast<void*>(p), size); });
        HarfBuzzFontBlob blob;
        blob.familyName = family;
        blob.fontStyle = style;
        blob.backing = std::make_shared<const FontData>(std::move(owner), static_cast<const uint8_t*>(bytes), size);
        fonts.push_back(std::move(blob));
        return;
    }
}
}
std::shared_ptr<const PortableFontCollection> PortableFontCollection::createSystem() {
    std::vector<HarfBuzzFontBlob> fonts;
    addSystemFace(fonts, "System", {"Roboto-Regular.ttf", "RobotoStatic-Regular.ttf"});
    addSystemFace(fonts, "System", {"Roboto-Bold.ttf", "RobotoStatic-Bold.ttf"}, Font::BOLD);
    addSystemFace(fonts, "System", {"Roboto-Italic.ttf", "RobotoStatic-Italic.ttf"}, Font::ITALIC);
    addSystemFace(fonts, "System", {"Roboto-BoldItalic.ttf", "RobotoStatic-BoldItalic.ttf"}, Font::BOLD | Font::ITALIC);
    addSystemFace(fonts, "monospace", {"DroidSansMono.ttf", "RobotoMono-Regular.ttf"});
    addSystemFace(fonts, "Noto Sans CJK", {"NotoSansCJK-Regular.ttc", "NotoSansCJK-Regular.otf"});
    addSystemFace(fonts, "Noto Sans CJK", {"NotoSansCJK-Bold.ttc", "NotoSansCJK-Bold.otf"}, Font::BOLD);
    addSystemFace(fonts, "Noto Sans Arabic", {"NotoNaskhArabic-Regular.ttf", "NotoSansArabic-Regular.ttf"});
    addSystemFace(fonts, "Noto Sans Hebrew", {"NotoSansHebrew-Regular.ttf"});
    addSystemFace(fonts, "Noto Sans Devanagari", {"NotoSansDevanagari-Regular.ttf", "NotoSansDevanagari-VF.ttf"});
    addSystemFace(fonts, "Noto Sans Bengali", {"NotoSansBengali-Regular.ttf", "NotoSansBengali-VF.ttf"});
    addSystemFace(fonts, "Noto Sans Tamil", {"NotoSansTamil-Regular.ttf", "NotoSansTamil-VF.ttf"});
    addSystemFace(fonts, "Noto Sans Telugu", {"NotoSansTelugu-Regular.ttf", "NotoSansTelugu-VF.ttf"});
    addSystemFace(fonts, "Noto Sans Malayalam", {"NotoSansMalayalam-Regular.ttf", "NotoSansMalayalam-VF.ttf"});
    addSystemFace(fonts, "Noto Sans Thai", {"NotoSansThai-Regular.ttf", "NotoSansThai-VF.ttf"});
    // New Android images split flags from the main color emoji face.
    addSystemFace(fonts, "Noto Sans Symbols", {"NotoSansSymbols-Regular-Subsetted.ttf"});
    addSystemFace(fonts, "Noto Sans Symbols Extra", {"NotoSansSymbols-Regular-Subsetted2.ttf"});
    addSystemFace(fonts, "SystemEmoji", {"NotoColorEmojiLegacy.ttf", "NotoColorEmoji.ttf"});
    addSystemFace(fonts, "SystemEmojiFlags", {"NotoColorEmojiFlags.ttf"});
    // Let collection creation validate the mapped font and calculate units/em.
    if (fonts.empty() || fonts.front().familyName != "System") return {};
    auto catalog = create(std::move(fonts));
    if (!catalog) return {};
    return fromProviders([catalog](const PlatformFontBridgeRequest& request) {
        auto resolved = request;
        if (resolved.familyName == "SystemFallback" || resolved.familyName == "sans-serif") resolved.familyName = "System";
        return catalog->resolveFont(resolved);
    }, [catalog](const PlatformFontCoverageRequest& request) {
        auto resolved = request;
        // The legacy emoji face has standalone regional-indicator placeholders;
        // flags must use Android's dedicated face even when those placeholders exist.
        if (request.codePoint >= 0x1f1e6 && request.codePoint <= 0x1f1ff) {
            resolved.font.familyName = "SystemEmojiFlags";
            PlatformFontBridgeRequest flags;
            flags.familyName = "SystemEmojiFlags";
            if (!catalog->resolveFont(flags).isValid()) resolved = request;
        }
        if (resolved.font.familyName == "SystemFallback") resolved.font.familyName = "System";
        auto result = catalog->resolveCoverage(resolved);
        result.request = request;
        return result;
    });
}
} // namespace md
#elif !defined(__APPLE__)
namespace md {
std::shared_ptr<const PortableFontCollection> PortableFontCollection::createSystem() { return {}; }
}
#endif
