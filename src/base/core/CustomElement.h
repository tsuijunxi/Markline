#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>

#include "CustomContentMeasure.h"
#include "InteractionTypes.h"
#include "RenderTypes.h"

namespace md {

class Graphics2D;
class Color;
class View;

enum class CustomElementKind { Tag, Image, LaTeX };
enum class CustomElementStructure { Inline, Block, MarkdownContainer };
enum class CustomElementPresentation { Drawable, HostedView };
enum class CustomElementStatus { Ready, Pending, Unsupported, Failed, Cancelled };
enum class CustomElementThreading { Serialized, Concurrent };

/// Built-in identities are distinct from user tag names; tags are normalized once.
struct CustomElementKey {
    CustomElementKind kind = CustomElementKind::Tag;
    std::string tag;

    static CustomElementKey image();
    static CustomElementKey latex();
    static CustomElementKey customTag(const std::string& name);

    bool operator<(const CustomElementKey& other) const;
    bool operator==(const CustomElementKey& other) const;
};

/// An owned request snapshot. Source offsets are UTF-8 bytes in the owning region.
struct CustomElementRequest {
    CustomElementKey key;
    CustomElementStructure structure = CustomElementStructure::Inline;
    std::map<std::string, std::string> attributes;
    std::string body;
    SourceRange sourceRange;
    std::string stableNodeId;
    bool displayMath = false;
};

/// A declaration is pure: it must not create UI or perform layout/network work.
/// Declining is permitted here only, before a container's child tree is parsed.
struct CustomElementDeclaration {
    bool handled = true;
    std::string markdownIdentifier;
    std::string markdownSource;
};

/// Valid only during prepare. A container may measure its already parsed body.
struct CustomElementLayoutContext : CustomContentMeasureContext {
    std::shared_ptr<Color> foreground;
    std::shared_ptr<Color> background;
    double rasterScale = 1.0;
    std::function<double(double)> measureMarkdown;

    bool sameLayoutInputs(const CustomElementLayoutContext& other) const;
};

/// Immutable, reusable paint data. Native adapters may materialize backend data,
/// but paint must never parse, measure or call back into a language runtime.
class CustomElementDrawable {
   public:
    virtual ~CustomElementDrawable() = default;

    virtual bool paint(Graphics2D& graphics, double x, double y, double width, double height) const = 0;

    virtual size_t memoryCost() const = 0;
};

/// Hosted views stay lazy: constructing the View wrapper must not create UI.
/// Each publication owns its own wrapper, rather than caching a mounted View.
struct PreparedCustomElement {
    ResourceSize size;
    CustomElementPresentation presentation = CustomElementPresentation::HostedView;
    std::shared_ptr<const CustomElementDrawable> drawable;
    std::shared_ptr<View> hostedView;
    std::string accessibilityText;
    FrameRect markdownRect;

    bool valid() const;
};

struct CustomElementPreparation {
    CustomElementStatus status = CustomElementStatus::Unsupported;
    std::shared_ptr<const PreparedCustomElement> element;

    bool ready() const;
};

class CustomElementProvider {
   public:
    virtual ~CustomElementProvider() = default;

    virtual CustomElementDeclaration declare(const CustomElementRequest&) const {
        return {};
    }

    virtual CustomElementPreparation prepare(const CustomElementRequest& request,
                                             const CustomElementLayoutContext& context) const = 0;

    // Serialized providers share a reentrant gate: preparing a Markdown container
    // can synchronously prepare another provider inside its child document.
    virtual CustomElementThreading threading() const {
        return CustomElementThreading::Serialized;
    }
};

}  // namespace md
