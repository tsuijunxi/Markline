//
//  PortableFontCollection.h
//  Markline
//
//  Created on 12/19/2026.
//

#pragma once

#include "FontFallbackRuntime.h"
#include "ParagraphLayoutRuntime.h"

#include <memory>
#include <vector>

namespace md {

// Immutable font assets/native table faces supplied by Flutter or HarmonyOS.
// A new collection gets a new identity; existing documents retain their old fonts.
class PortableFontCollection final : public std::enable_shared_from_this<PortableFontCollection> {
public:
    // Registration order is fallback priority. Duplicate family/style pairs are rejected.
    // Byte vectors are transferred to shared backing rather than copied per shape.
    static std::shared_ptr<const PortableFontCollection> create(std::vector<HarfBuzzFontBlob> fonts);

    uint64_t generation() const { return generation_; }
    const std::string& primaryFamily() const { return fonts_.front().familyName; }
    HarfBuzzFontBlob resolveFont(const PlatformFontBridgeRequest& request) const;
    PlatformFontCoverageResult resolveCoverage(const PlatformFontCoverageRequest& request) const;
    std::shared_ptr<FontFallbackRuntime> createTextRuntime() const;
    std::shared_ptr<ParagraphLayoutRuntime> createLayoutRuntime(int fontSize) const;

private:
    PortableFontCollection() = default;
    const HarfBuzzFontBlob* find(const std::string& family, int style) const;
    std::vector<HarfBuzzFontBlob> fonts_;
    uint64_t generation_ = 0;
};

} // namespace md
