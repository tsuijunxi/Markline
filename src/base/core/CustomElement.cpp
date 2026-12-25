#include "CustomElement.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <tuple>

#include "Color.h"
#include "View.h"

namespace md {

CustomElementKey CustomElementKey::image() {
    return {CustomElementKind::Image, {}};
}

CustomElementKey CustomElementKey::latex() {
    return {CustomElementKind::LaTeX, {}};
}

CustomElementKey CustomElementKey::customTag(const std::string& name) {
    if (name.empty() || name.size() > 128)
        throw std::invalid_argument("Invalid custom element tag");
    std::string normalized;
    normalized.reserve(name.size());
    for (const unsigned char c : name) {
        const char lower = c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : static_cast<char>(c);
        if (!((lower >= 'a' && lower <= 'z') ||
              (!normalized.empty() && ((lower >= '0' && lower <= '9') || lower == '-' || lower == '_'))))
            throw std::invalid_argument("Invalid custom element tag");
        normalized.push_back(lower);
    }
    if (normalized == "img")
        return image();
    return {CustomElementKind::Tag, std::move(normalized)};
}

bool CustomElementKey::operator<(const CustomElementKey& other) const {
    return std::tie(kind, tag) < std::tie(other.kind, other.tag);
}

bool CustomElementKey::operator==(const CustomElementKey& other) const {
    return kind == other.kind && tag == other.tag;
}

bool CustomElementLayoutContext::sameLayoutInputs(const CustomElementLayoutContext& other) const {
    const auto equalColor = [](const std::shared_ptr<Color>& a, const std::shared_ptr<Color>& b) {
        return a == b || (a && b && a->equals(*b));
    };
    return CustomContentMeasureContext::operator==(other) && equalColor(foreground, other.foreground) &&
           equalColor(background, other.background) && rasterScale == other.rasterScale;
}

bool PreparedCustomElement::valid() const {
    constexpr double maximum = 32768.0;
    if (!std::isfinite(size.width) || !std::isfinite(size.height) || !std::isfinite(size.depth) || size.width <= 0 ||
        size.width > maximum || size.height < 0 || size.depth < 0 || size.height + size.depth <= 0 ||
        size.height + size.depth > maximum)
        return false;
    if (!std::isfinite(markdownRect.x) || !std::isfinite(markdownRect.y) || !std::isfinite(markdownRect.width) ||
        !std::isfinite(markdownRect.height) || markdownRect.x < 0 || markdownRect.y < 0 || markdownRect.width < 0 ||
        markdownRect.height < 0 || markdownRect.x + markdownRect.width > size.width + 0.01 ||
        markdownRect.y + markdownRect.height > size.height + size.depth + 0.01)
        return false;
    switch (presentation) {
        case CustomElementPresentation::Drawable:
            return drawable && !hostedView;
        case CustomElementPresentation::HostedView:
            return hostedView && !drawable;
    }
    return false;
}

bool CustomElementPreparation::ready() const {
    return (status == CustomElementStatus::Ready || status == CustomElementStatus::Pending) && element &&
           element->valid();
}

}  // namespace md
