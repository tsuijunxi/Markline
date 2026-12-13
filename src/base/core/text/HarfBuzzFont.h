//
//  HarfBuzzFont.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "HarfBuzzTextShaper.h"
#include "FontData.h"
#include "InlineItem.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace md {

namespace adapters { struct HarfBuzzFace; }

struct HarfBuzzFontBlob {
    std::string familyName;
    int fontStyle = 0;
    int unitsPerEm = 0;
    unsigned int faceIndex = 0;
    std::string fingerprint;
    std::vector<uint8_t> data;
    std::shared_ptr<const std::vector<uint8_t>> sharedData;
    // Optional immutable shared/mapped backing; legacy vector providers remain supported.
    std::shared_ptr<const FontData> backing;
    std::shared_ptr<const std::vector<double>> horizontalAdvances;
    // May also provide table-backed data with no contiguous bytes. Such providers
    // must supply an immutable instance fingerprint. The face retains its tables.
    // Owned with the existing blob cache; never shared mutable shaping state.
    std::shared_ptr<const adapters::HarfBuzzFace> face;
    // Immutable native font-instance state, shared with the existing blob cache.
    std::shared_ptr<const std::vector<FontVariationAxis>> variations;
    bool applyFontTracking = true;

    bool isValid() const;
    const uint8_t* bytes() const;
    size_t byteSize() const;
    bool sharesBackingWith(const HarfBuzzFontBlob& other) const;
    static HarfBuzzFontBlob fromBytes(const std::string& familyName, int fontStyle, int unitsPerEm, const std::vector<uint8_t>& data);
};

struct HarfBuzzFontRequest {
    std::string familyName;
    int fontStyle = 0;
    int fontSize = 10;
    std::string language;
};

struct HarfBuzzFontLifecycleOptions {
    unsigned int faceIndex = 0;
    int xScale = 0;
    int yScale = 0;
    std::vector<FontVariationAxis> variations;
};

struct HarfBuzzFontHandle {
    HarfBuzzFontRequest request;
    HarfBuzzFontBlob blob;
    HarfBuzzFontLifecycleOptions options;
    std::string cacheKey;
#if defined(DEBUG) && DEBUG
    std::string diagnostic;
#endif

    bool valid() const;
    // Moves temporary font storage; lvalue callers keep an independent blob copy.
    static HarfBuzzFontHandle prepare(const HarfBuzzFontRequest& request, HarfBuzzFontBlob blob,
        const HarfBuzzFontLifecycleOptions& options = HarfBuzzFontLifecycleOptions());
};

// Published shaping needs font identity and backing ownership, not the request,
// scales, feature settings, or the full provider blob description.
struct HarfBuzzRetainedFont {
    std::string cacheKey;
    std::shared_ptr<const FontData> backing;
    std::shared_ptr<const std::vector<uint8_t>> sharedData;
    std::shared_ptr<const adapters::HarfBuzzFace> face;
    // Preserve legacy vector providers without allocating a new shared owner.
    std::vector<uint8_t> data;
    unsigned int faceIndex = 0;
    bool sourceValid = false;

    bool valid() const { return sourceValid && !cacheKey.empty(); }
    const uint8_t* bytes() const;
    size_t byteSize() const;
    bool sharesBackingWith(const HarfBuzzRetainedFont& other) const;
    static HarfBuzzRetainedFont retain(HarfBuzzFontHandle&& handle);
};

using HarfBuzzFontProvider = std::function<HarfBuzzFontBlob(const HarfBuzzFontRequest& request)>;

}
