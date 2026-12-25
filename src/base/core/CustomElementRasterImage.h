#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace md {

class Graphics2D_iOS;
class Graphics2D_Android;
class HarmonyGraphics;

/// Backend data is retained by the immutable image, never a global image cache.
class CustomElementRasterBackend {
   public:
    virtual ~CustomElementRasterBackend() = default;
    virtual size_t memoryCost() const = 0;
};

/// Owned PNG data. Native decoders materialize once during preparation; drawing
/// only consumes the prepared backend resource. Pixel bounds cap decoded memory.
class CustomElementRasterImage final {
   public:
    explicit CustomElementRasterImage(std::vector<uint8_t> png);
    CustomElementRasterImage(const CustomElementRasterImage&) = delete;
    CustomElementRasterImage& operator=(const CustomElementRasterImage&) = delete;

    const std::vector<uint8_t>& png() const {
        return png_;
    }
    uint32_t pixelWidth() const {
        return width_;
    }
    uint32_t pixelHeight() const {
        return height_;
    }
    size_t memoryCost() const;

   private:
    friend class Graphics2D_iOS;
    friend class Graphics2D_Android;
    friend class HarmonyGraphics;

    template <class Backend>
    std::shared_ptr<const Backend> backend() const {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& resource : backends_)
            if (auto found = std::dynamic_pointer_cast<const Backend>(resource))
                return found;
        return {};
    }

    template <class Backend, class Factory>
    std::shared_ptr<const Backend> prepareBackend(Factory factory) const {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& resource : backends_)
            if (auto found = std::dynamic_pointer_cast<const Backend>(resource))
                return found;
        auto resource = factory();
        if (resource)
            backends_.push_back(resource);
        return resource;
    }

    const std::vector<uint8_t> png_;
    uint32_t width_ = 0, height_ = 0;
    mutable std::mutex mutex_;
    mutable std::vector<std::shared_ptr<const CustomElementRasterBackend>> backends_;
};

}  // namespace md
