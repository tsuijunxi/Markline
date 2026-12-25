#include "CustomElementRasterImage.h"

#include <cstring>
#include <stdexcept>

#include <utility>

namespace md {

CustomElementRasterImage::CustomElementRasterImage(std::vector<uint8_t> png) : png_(std::move(png)) {
    const uint8_t signature[] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (png_.size() < 33 || png_.size() > 16 * 1024 * 1024 || std::memcmp(png_.data(), signature, 8) || png_[8] ||
        png_[9] || png_[10] || png_[11] != 13 || std::memcmp(png_.data() + 12, "IHDR", 4))
        throw std::invalid_argument("Invalid custom element PNG header");
    const auto integer = [&](size_t offset) {
        return (uint32_t(png_[offset]) << 24) | (uint32_t(png_[offset + 1]) << 16) | (uint32_t(png_[offset + 2]) << 8) |
               uint32_t(png_[offset + 3]);
    };
    width_ = integer(16);
    height_ = integer(20);
    if (!width_ || !height_ || width_ > 8192 || height_ > 8192 || uint64_t(width_) * height_ > 16 * 1024 * 1024)
        throw std::invalid_argument("Custom element raster exceeds pixel bounds");
}

size_t CustomElementRasterImage::memoryCost() const {
    std::lock_guard<std::mutex> lock(mutex_);
    size_t result = sizeof(*this) + png_.size();
    for (const auto& backend : backends_)
        result += backend->memoryCost();
    return result;
}

}  // namespace md
