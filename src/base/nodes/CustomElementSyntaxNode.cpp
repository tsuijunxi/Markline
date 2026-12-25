#include "CustomElementSyntaxNode.h"

#include <cmath>
#include <stdexcept>

#include "CustomContainerSpecNode.h"
#include "CustomElementView.h"
#include "LeafRenderNode.h"
#include "SpecNode.h"
#include "TextSpecNode.h"

#include <utility>

namespace md {
namespace {

CustomElementLayoutContext layoutContext(const LayoutEnvironment& environment) {
    CustomElementLayoutContext context;
    context.constraints = environment.constraints;
    context.fontName = environment.fontName;
    context.fontSize = environment.fontSize;
    context.fontStyle = environment.fontStyle;
    context.rasterScale = environment.rasterScale;
    context.foreground = environment.foreground;
    context.background = environment.background;
    return context;
}

std::string alternateText(const CustomElementRequest& request) {
    const auto alt = request.attributes.find("alt");
    if (alt != request.attributes.end())
        return alt->second;
    if (!request.body.empty())
        return request.body;
    const auto title = request.attributes.find("title");
    return title != request.attributes.end() ? title->second : std::string();
}

class CustomElementRenderNode final : public LeafRenderNode {
   public:
    CustomElementRenderNode(CustomElementRequest request, std::shared_ptr<const CustomElementBinding> binding,
                            const RenderNodeMetadata& metadata)
        : LeafRenderNode({}, RenderNodeKind::CustomView, metadata),
          request_(std::move(request)),
          binding_(std::move(binding)) {
        setText(alternateText(request_));
    }

    bool supportsStructuralReuse() const override {
        return false;
    }

    bool hasCustomMeasurement() const override {
        return true;
    }

    std::unique_ptr<RenderNode> clone() const override {
        auto copy = std::make_unique<CustomElementRenderNode>(request_, binding_, RenderNodeMetadata{});
        cloneInto(*copy);
        return copy;
    }

    IntrinsicSize measure(const MeasureContext& input) override {
        const auto resolved = resolveEnvironment(input);
        const auto context = layoutContext(resolved);
        if (!measured_ || !context.sameLayoutInputs(lastContext_)) {
            measured_ = true;
            lastContext_ = context;
            CustomElementPreparation result;
            try {
                result = binding_->prepare(request_, context);
            } catch (const std::exception&) {
                result = {CustomElementStatus::Failed, {}};
            }
            if (result.ready()) {
                const auto& size = result.element->size;
                intrinsicSize_ = {size.width, size.width, size.height + size.depth, size.height, size.depth};
                platformView_ = std::make_shared<CustomElementView>(result.element);
                kind_ = RenderNodeKind::CustomView;
                if (!result.element->accessibilityText.empty())
                    setText(result.element->accessibilityText);
            } else {
                // A provider's failure is a stable content fallback, not a second
                // provider invocation or an invalid partially published object.
                platformView_.reset();
                kind_ = RenderNodeKind::Text;
                setText(alternateText(request_));
                intrinsicSize_ = {};
            }
        }
        return kind_ == RenderNodeKind::Text ? LeafRenderNode::measure(input) : intrinsicSize_;
    }

    void layout(const LayoutContext& context) override {
        measure(context);
        LeafRenderNode::layout(context);
        if (kind_ == RenderNodeKind::CustomView)
            baseline_ = intrinsicSize_.ascent;
    }

   private:
    CustomElementRequest request_;
    std::shared_ptr<const CustomElementBinding> binding_;
    CustomElementLayoutContext lastContext_;
    bool measured_ = false;
};

class CustomElementSpecNode final : public SpecNode {
   public:
    CustomElementSpecNode(CustomElementRequest request, std::shared_ptr<const CustomElementBinding> binding)
        : request_(std::move(request)), binding_(std::move(binding)) {}

    std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const override {
        return std::make_unique<CustomElementRenderNode>(request_, binding_, renderMetadata(overrides));
    }

   private:
    CustomElementRequest request_;
    std::shared_ptr<const CustomElementBinding> binding_;
};

}  // namespace

CustomElementSyntaxNode::CustomElementSyntaxNode(std::shared_ptr<const CustomElementRegistrySnapshot> registry,
                                                 CustomElementRequest request)
    : SyntaxNode(request.key.kind == CustomElementKind::Image ? "img"
                 : request.key.kind == CustomElementKind::LaTeX
                     ? (request.displayMath ? "latex-math-display" : "latex-math")
                     : request.key.tag,
                 request.attributes),
      registry_(std::move(registry)),
      input_(std::move(request)) {}

bool CustomElementSyntaxNode::isCustomInline() const {
    return input_.structure == CustomElementStructure::Inline;
}
bool CustomElementSyntaxNode::isCustomContainer() const {
    return input_.structure == CustomElementStructure::MarkdownContainer;
}
SyntaxNodeType CustomElementSyntaxNode::getNodeType() {
    return isCustomInline() ? SyntaxNodeType::SyntaxNodeTypeInline : SyntaxNodeType::SyntaxNodeTypeBlock;
}

CustomElementRequest CustomElementSyntaxNode::request() const {
    auto result = input_;
    result.sourceRange = getSourceRange();
    result.stableNodeId = stableNodeId();
    result.attributes = mAttributes;
    if (!isCustomContainer()) {
        result.body.clear();
        for (const auto& child : mChildren)
            if (child)
                result.body += child->getRawContent();
    }
    return result;
}

void CustomElementSyntaxNode::prepareCustomContent(
    const std::string& body, const std::function<std::shared_ptr<SyntaxNode>(const std::string&)>& parseMarkdown) {
    input_.body = body;
    try {
        container_ = registry_->resolve(request());
    } catch (const std::exception&) {
        container_ = {};
    }
    if (!container_.binding)
        return;
    replaceChildren(parseMarkdown(container_.declaration.markdownSource)->mChildren);
}

std::shared_ptr<SpecNode> CustomElementSyntaxNode::buildSpecNode() {
    auto input = request();
    ResolvedCustomElement resolved;
    try {
        resolved = isCustomContainer() ? container_ : registry_->resolve(input);
    } catch (const std::exception&) {
        return bindSpecNode(std::make_shared<TextSpecNode>(alternateText(input)));
    }
    if (!resolved.binding)
        return bindSpecNode(std::make_shared<TextSpecNode>(alternateText(input)));
    if (!isCustomContainer()) {
        auto spec = bindSpecNode(std::make_shared<CustomElementSpecNode>(input, resolved.binding));
        if (input.key.kind == CustomElementKind::Image) {
            const auto src = input.attributes.find("src");
            if (src != input.attributes.end() && !src->second.empty())
                spec->interaction = InteractionSpec(HitRegionRoleImage, src->second, getSourceRange(), stableNodeId());
        }
        return spec;
    }

    auto source = std::make_shared<MarkdownRegionSource>();
    source->identifier = stableNodeId() + "/" + resolved.declaration.markdownIdentifier;
    source->source = resolved.declaration.markdownSource;
    source->ownerRange = getSourceRange();
    std::vector<std::shared_ptr<SpecNode>> children;
    for (const auto& child : mChildren)
        if (child)
            children.push_back(child->buildSpecNode());
    return bindSpecNode(
        std::make_shared<CustomContainerSpecNode>(std::move(children), source, std::move(input), resolved.binding));
}

}  // namespace md
