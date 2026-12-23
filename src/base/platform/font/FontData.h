//
//  FontData.h
//  Markline
//
//  Created by tsuijunxi on 12/12/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>
#include <utility>

namespace md {

// Immutable byte view with explicit ownership. The owner may be a vector or a
// read-only mapped file; every font/face that reads the view retains this object.
class FontData final {
public:
    FontData(std::shared_ptr<const void> owner, const uint8_t* bytes, size_t size)
        : owner_(std::move(owner)), bytes_(owner_ ? bytes : nullptr), size_(bytes_ ? size : 0) {}

    static std::shared_ptr<const FontData> fromVector(std::shared_ptr<const std::vector<uint8_t>> bytes) {
        if (!bytes || bytes->empty()) return {};
        return std::make_shared<const FontData>(bytes, bytes->data(), bytes->size());
    }
    const uint8_t* data() const { return bytes_; }
    size_t size() const { return size_; }
    bool empty() const { return !size_; }
    uint8_t operator[](size_t index) const { return bytes_[index]; }

private:
    std::shared_ptr<const void> owner_;
    const uint8_t* bytes_;
    size_t size_;
};

} // namespace md
