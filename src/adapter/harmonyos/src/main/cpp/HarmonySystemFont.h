#pragma once

#include "FontData.h"
#include "HarmonyFontMatch.h"
#include <cstring>
#include <fcntl.h>
#include <mutex>
#include <string>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace md {
namespace harmony_fonts {

// Only consider immutable OS files. A family is a caller-defined alias, and
// system font fallbacks for a given character can have different glyph IDs.
struct MappedFont {
    FontData data;
    std::unique_ptr<DrawingFaces> face;

    MappedFont(std::shared_ptr<void> mapping, size_t size)
        : data(mapping, static_cast<const uint8_t*>(mapping.get()), size) {}
};

struct Candidate {
    const char* path;
    size_t size = 0;
    std::weak_ptr<MappedFont> active;

    explicit Candidate(const char* file) : path(file) {
        struct stat st{};
        if (stat(path, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0)
            size = static_cast<size_t>(st.st_size);
    }

    // Without an input snapshot the trusted read-only file is the source.
    std::shared_ptr<MappedFont> openMapping(const uint8_t* bytes = nullptr) {
        if (!size) return {};
        if (auto font = active.lock()) {
            return !bytes || std::memcmp(font->data.data(), bytes, size) == 0 ? font : nullptr;
        }
        const int fd = open(path, O_RDONLY | O_CLOEXEC);
        if (fd < 0) return {};
        struct stat st{};
        void* addr = MAP_FAILED;
        if (fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_size == static_cast<off_t>(size))
            addr = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
        close(fd);
        if (addr == MAP_FAILED) return {};
        std::shared_ptr<void> mapping(addr, [length = size](void* p) { munmap(p, length); });
        if (bytes) {
            if (std::memcmp(addr, bytes, size) != 0) return {};
            // Only the compatibility path faults in every page for comparison.
            (void)madvise(addr, size, MADV_DONTNEED);
        }
        auto font = std::make_shared<MappedFont>(std::move(mapping), size);
        active = font;
        return font;
    }
};

struct SystemFonts {
    std::mutex mutex;
    Candidate files[15] = {
        Candidate("/system/fonts/HarmonyOS_Sans.ttf"),
        Candidate("/system/fonts/HarmonyOS_Sans_SC.ttf"),
        Candidate("/system/fonts/HarmonyOS_Sans_SC_Regular.ttf"),
        Candidate("/system/fonts/HarmonyOS_Sans_Naskh_Arabic.ttf"),
        Candidate("/system/fonts/HMOSColorEmojiCompat.ttf"),
        Candidate("/system/fonts/HMOSColorEmojiFlags.ttf"),
        Candidate("/system/fonts/HarmonyOS_Sans_Emoji.ttf"),
        Candidate("/system/fonts/NotoColorEmoji.ttf"),
        Candidate("/system/fonts/NotoSansBengali[wdth,wght].ttf"),
        Candidate("/system/fonts/NotoSansDevanagari[wdth,wght].ttf"),
        Candidate("/system/fonts/NotoSansHebrew[wdth,wght].ttf"),
        Candidate("/system/fonts/NotoSansMalayalam[wdth,wght].ttf"),
        Candidate("/system/fonts/NotoSansTamil[wdth,wght].ttf"),
        Candidate("/system/fonts/NotoSansTelugu[wdth,wght].ttf"),
        Candidate("/system/fonts/NotoSansThai[wdth,wght].ttf"),
    };

    static SystemFonts& instance() {
        static SystemFonts fonts;
        return fonts;
    }

    std::shared_ptr<const FontData> match(const uint8_t* bytes, size_t size) {
        std::lock_guard<std::mutex> lock(mutex);
        for (auto& file : files) {
            if (file.size != size || !bytes) continue;
            if (auto font = file.openMapping(bytes))
                return std::shared_ptr<const FontData>(font, &font->data);
        }
        return {};
    }

    // Never pass an application-provided path to open(). Only the basenames
    // of known system fonts are accepted, including on restricted devices.
    std::shared_ptr<const FontData> load(const std::string& name) {
        std::lock_guard<std::mutex> lock(mutex);
        for (auto& file : files) {
            if (name != std::strrchr(file.path, '/') + 1) continue;
            if (auto font = file.openMapping())
                return std::shared_ptr<const FontData>(font, &font->data);
            break;
        }
        return {};
    }

    // Create on first paint, not on the ArkTS thread at registration. The
    // aliasing FontData handle keeps both the mapping and borrowed face alive.
    DrawingFaces* typeface(const std::shared_ptr<const FontData>& data) {
        if (!data) return nullptr;
        std::lock_guard<std::mutex> lock(mutex);
        for (auto& file : files) {
            if (file.size != data->size()) continue;
            auto font = file.active.lock();
            if (!font || data.get() != &font->data) continue;
            if (!font->face) font->face = std::make_unique<DrawingFaces>(file.path, font->data);
            return font->face.get();
        }
        return nullptr;
    }
};

} // namespace harmony_fonts
} // namespace md
