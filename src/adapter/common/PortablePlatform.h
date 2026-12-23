//
//  PortablePlatform.h
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "PortableFontCollection.h"
#include "Color.h"
#include "GlyphRunPaint.h"
#include <memory>

namespace md {

class Font;

// Scope the legacy factory calls to this build/paint, never to a process-wide
// mutable font catalog. Nested scopes restore their caller's collection.
class PortablePlatformScope final {
public:
    explicit PortablePlatformScope(std::shared_ptr<const PortableFontCollection> fonts);
    ~PortablePlatformScope();
    PortablePlatformScope(const PortablePlatformScope&) = delete;
    PortablePlatformScope& operator=(const PortablePlatformScope&) = delete;
private:
    std::shared_ptr<const PortableFontCollection> previous_;
};

// Legacy marker/chrome commands have no retained paragraph glyph run. Shape
// those with the same native font runtime, on the paint-list build worker.
std::vector<GlyphRunPaintRequest> shapePortableText(const std::string& text,
    const std::shared_ptr<Font>& font, double x, double baseline, std::string* failure = nullptr);

class PortableColor final : public Color {
public:
    explicit PortableColor(uint32_t argb) : argb(argb) {}
    bool equals(const Color& other) const noexcept override;
    const uint32_t argb;
};

} // namespace md
