#pragma once

namespace md {

class Color {
public:
    virtual ~Color() = default;
    // Unknown custom colors retain conservative identity comparison.
    virtual bool equals(const Color& other) const noexcept { return this == &other; }
};

} // namespace md
