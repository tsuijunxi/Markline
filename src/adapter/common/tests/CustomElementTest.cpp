#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>

#include "CustomElementRegistry.h"
#include "CustomElementView.h"
#include "FactoryProvider.h"
#include "Graphics2D.h"
#include "GraphicsFactory.h"
#include "PortablePaintList.h"
#include "PortablePlatform.h"
#include "RenderDocument.h"
#include "RenderDocumentBuilder.h"

using namespace md;
namespace {
class Box final : public CustomElementDrawable {
   public:
    bool paint(Graphics2D& g, double x, double y, double width, double height) const override {
        g.setColor(FactoryProvider::getInstance()->getGraphicsFactory()->createColor(0x00aa00ffu, true));
        g.fillRect(x, y, width, height);
        return true;
    }
    size_t memoryCost() const override {
        return sizeof(*this);
    }
};

class Provider final : public CustomElementProvider {
   public:
    explicit Provider(double width) : width(width) {}
    double width;
    bool container = false;
    bool decline = false;
    bool fail = false;
    mutable int prepares = 0;
    mutable std::string body;

    CustomElementDeclaration declare(const CustomElementRequest& request) const override {
        if (decline)
            return {false, {}, {}};
        if (!container || request.structure != CustomElementStructure::MarkdownContainer)
            return {};
        assert(request.body.find("opaque") != std::string::npos);
        return {true, "description",
                "## Card heading\n\nInside **body** with [link](https://example.test/card). <badge alt=\"Nested\"/>"};
    }

    CustomElementPreparation prepare(const CustomElementRequest& request,
                                     const CustomElementLayoutContext& context) const override {
        ++prepares;
        body = request.body;
        if (fail)
            return {CustomElementStatus::Failed, {}};
        auto value = std::make_shared<PreparedCustomElement>();
        value->presentation = CustomElementPresentation::Drawable;
        value->drawable = std::make_shared<Box>();
        value->size = {width, 16, 4};
        if (container && request.structure == CustomElementStructure::MarkdownContainer) {
            const double insideWidth = context.constraints.maxWidth - 24;
            const double insideHeight = context.measureMarkdown(insideWidth);
            value->size = {context.constraints.maxWidth, insideHeight + 20, 0};
            value->markdownRect = {12, 10, insideWidth, insideHeight};
        }
        value->accessibilityText = request.key.kind == CustomElementKind::LaTeX ? "formula" : "badge";
        return {CustomElementStatus::Ready, value};
    }
};
}  // namespace

int main(int argc, char** argv) {
    assert(argc == 2);
    std::ifstream file(argv[1], std::ios::binary);
    assert(file);
    HarfBuzzFontBlob font;
    font.familyName = "Body";
    font.data.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    auto fonts = PortableFontCollection::create({font});
    assert(fonts);
    PortablePlatformScope scope(fonts);
    auto param = std::make_shared<MLBuildParam>();
    param->fontName = "Body";
    param->maxWidth = 240;
    param->fontSize = 16;
    param->enableMath = true;
    RenderDocumentBuilder builder(param);
    builder.callback = [](const std::string& error) { std::cerr << error << '\n'; };
    builder.setParagraphLayoutRuntime(fonts->createLayoutRuntime(16));
    MarkdownExtensionOptions policy;
    policy.allowedCustomHtmlTags = {"badge", "business-card"};
    policy.overrides.push_back({MarkdownExtensionId::LatexMathSpans, true});
    builder.setExtensionOptions(policy);
    auto badge = std::make_shared<Provider>(32);
    auto image = std::make_shared<Provider>(50);
    auto math = std::make_shared<Provider>(60);
    auto card = std::make_shared<Provider>(240);
    card->container = true;
    CustomElementRegistry registry;
    registry.registerProvider(CustomElementKey::customTag("badge"), badge);
    registry.registerProvider(CustomElementKey::image(), image);
    registry.registerProvider(CustomElementKey::latex(), math);
    registry.registerProvider(CustomElementKey::customTag("business-card"), card,
                              CustomElementStructure::MarkdownContainer);
    builder.setCustomElementRegistry(registry.snapshot());
    const std::string source =
        "Before <badge alt=\"Badge\"/> after.\n\n![Photo](https://example.test/photo.png)\n\nFormula $x+1$ end.\n\n"
        "<business-card>opaque payload</business-card>\n\nLast.";
    auto document = builder.build(source);
    assert(document);
    assert(badge->prepares > 0 && image->prepares > 0 && math->prepares > 0 && card->prepares > 0);
    assert(math->body == "x+1");
    const auto plan = document->renderPlan();
    assert(plan && plan->validate().ready());
    int elements = 0;
    for (const auto& command : plan->commands)
        if (std::dynamic_pointer_cast<CustomElementView>(command.payload.platformView))
            ++elements;
    assert(elements >= 4);
    auto paint = PortablePaintList::create(plan, fonts, 0xff111111);
    assert(paint && !paint->items.empty());
    assert(document->findText("Inside body").size() == 1);
    assert(document->findText("opaque payload").empty());
    assert(document->findText("Last.").size() == 1);
    // New registrations do not change an already published plan.
    registry.registerProvider(CustomElementKey::customTag("badge"), std::make_shared<Provider>(80));
    const auto oldPlan = document->renderPlan();
    builder.setCustomElementRegistry(registry.snapshot());
    auto next = builder.build(source);
    assert(next && oldPlan == document->renderPlan());
    auto oldPaint = PortablePaintList::create(oldPlan, fonts, 0xff111111);
    assert(oldPaint);
    std::weak_ptr<RenderDocument> lifetime = document;
    document.reset();
    assert(lifetime.expired());
    // The independent plan still owns its immutable drawable publications.
    assert(PortablePaintList::create(oldPlan, fonts, 0xff111111));
    // Serialized preparation can reenter the same provider while measuring a
    // Markdown body. This used to deadlock with a non-recursive provider lock.
    registry.registerProvider(CustomElementKey::customTag("badge"), card);
    builder.setCustomElementRegistry(registry.snapshot());
    assert(builder.build(source));

    // A preparation failure remains readable text and does not call a builtin.
    auto failed = std::make_shared<Provider>(40);
    failed->fail = true;
    auto builtin = std::make_shared<Provider>(20);
    CustomElementRegistry failures;
    failures.registerBuiltin(CustomElementKey::image(), builtin);
    failures.registerProvider(CustomElementKey::image(), failed);
    failures.registerProvider(CustomElementKey::customTag("badge"), failed);
    builder.setCustomElementRegistry(failures.snapshot());
    auto fallback =
        builder.build("Read <badge alt=\"Broken badge\"/> then ![Broken image](https://example.test/image.png).");
    assert(fallback && failed->prepares == 2 && builtin->prepares == 0);
    assert(fallback->findText("Broken badge").size() == 1 && fallback->findText("Broken image").size() == 1);
    assert(PortablePaintList::create(fallback->renderPlan(), fonts, 0xff111111));

    auto emptyFallback = builder.build("<badge/>");
    assert(emptyFallback && PortablePaintList::create(emptyFallback->renderPlan(), fonts, 0xff111111));

    auto declined = std::make_shared<Provider>(40);
    declined->decline = true;
    failures.registerProvider(CustomElementKey::image(), declined);
    builder.setCustomElementRegistry(failures.snapshot());
    auto delegated = builder.build("![Photo](https://example.test/image.png)");
    assert(delegated && declined->prepares == 0 && builtin->prepares > 0);

    failures.registerProvider(CustomElementKey::customTag("business-card"), declined,
                              CustomElementStructure::MarkdownContainer);
    builder.setCustomElementRegistry(failures.snapshot());
    auto declinedCard = builder.build("<business-card>Opaque fallback</business-card>");
    assert(declinedCard && declinedCard->findText("Opaque fallback").size() == 1);
    auto failedCard = std::make_shared<Provider>(240);
    failedCard->container = true;
    failedCard->fail = true;
    failures.registerProvider(CustomElementKey::customTag("business-card"), failedCard,
                              CustomElementStructure::MarkdownContainer);
    builder.setCustomElementRegistry(failures.snapshot());
    auto readableCard = builder.build("<business-card>opaque payload</business-card>");
    assert(readableCard && readableCard->findText("Inside body").size() == 1);
    assert(PortablePaintList::create(readableCard->renderPlan(), fonts, 0xff111111));
    std::cout << "CustomElement pipeline: custom tags, image override, LaTeX body, container ownership, drawing and "
                 "retained publications passed\n";
}
