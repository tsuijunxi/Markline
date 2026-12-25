#include <stdexcept>
#include "CustomElementRegistry.h"
#include "ImageSyntaxNode.h"
#import "ImageView_iOS.h"
#import "MarklineCustomElementInternal.h"
#import "MarklineParam.h"
#include "RenderDocumentBuilder.h"
#include "ValueBridge.h"
#include "View_iOS.h"

namespace md {
namespace {

class BusinessProvider final : public CustomElementProvider {
   public:
    explicit BusinessProvider(MarklineCustomElementProvider *provider) : provider_(provider) {}

    CustomElementThreading threading() const override {
        return provider_.concurrent ? CustomElementThreading::Concurrent : CustomElementThreading::Serialized;
    }

    CustomElementDeclaration declare(const CustomElementRequest &request) const override {
        @autoreleasepool {
            if (!provider_.declaration) return {};
            auto *input = [[MarklineCustomElementRequest alloc] initWithCoreRequest:request];
            MarklineCustomElementDeclaration *result = nil;
            @try {
                result = provider_.declaration(input);
            } @catch (NSException *exception) {
                throw std::invalid_argument(exception.reason.UTF8String ?: "CustomElement declaration failed");
            }
            if (!result) throw std::invalid_argument("CustomElement declaration is missing");
            return {result.handled != NO, ValueBridge::utf8(result.markdownIdentifier),
                    ValueBridge::utf8(result.markdownSource)};
        }
    }

    CustomElementPreparation prepare(const CustomElementRequest &request,
                                     const CustomElementLayoutContext &context) const override {
        @autoreleasepool {
            auto *input = [[MarklineCustomElementRequest alloc] initWithCoreRequest:request];
            auto *layout = [[MarklineCustomElementContext alloc] initWithCoreContext:context];
            MarklinePreparedCustomElement *result = nil;
            @try {
                result = provider_.prepare(input, layout);
            } @catch (NSException *exception) {
                throw std::invalid_argument(exception.reason.UTF8String ?: "CustomElement preparation failed");
            } @finally {
                [layout expire];
            }
            if (!result) return {CustomElementStatus::Failed, {}};
            auto product = [result coreElement];
            if (auto view = std::dynamic_pointer_cast<View_iOS>(product->hostedView))
                view->setReuseIdentity(provider_, request, context, product->size, product->markdownRect,
                                       result.revision);
            return {static_cast<CustomElementStatus>(result.status), std::move(product)};
        }
    }

   private:
    MarklineCustomElementProvider *provider_;
};

class ImageSizing final : public ImageSyntaxNode {
   public:
    using ImageSyntaxNode::ImageSyntaxNode;
    using ImageSyntaxNode::resolvedImageData;
};

class BuiltinImageProvider final : public CustomElementProvider {
   public:
    explicit BuiltinImageProvider(std::shared_ptr<MLBuildParam> param) : param_(std::move(param)) {}
    CustomElementThreading threading() const override { return CustomElementThreading::Concurrent; }

    CustomElementPreparation prepare(const CustomElementRequest &request,
                                     const CustomElementLayoutContext &context) const override {
        const auto src = request.attributes.find("src");
        if (src == request.attributes.end() || src->second.empty()) return {CustomElementStatus::Unsupported, {}};
        auto param = std::make_shared<MLBuildParam>(*param_);
        if (context.constraints.maxWidth > 0) param->maxWidth = context.constraints.maxWidth;
        const auto data = ImageSizing("img", request.attributes, param).resolvedImageData(request.body);
        ViewRenderBlock create = ^UIView *(NSDictionary *, double, double, double) {
            return [[ImageView_iOS alloc] initWithImageData:data buildParam:param deferLoading:YES];
        };
        auto result = std::make_shared<PreparedCustomElement>();
        result->size = {data->width, data->height, 0};
        result->accessibilityText = data->alt;
        result->hostedView = std::make_shared<View_iOS>(data->width, data->height, 0, create, @{});
        return {CustomElementStatus::Pending, result};
    }

   private:
    const std::shared_ptr<MLBuildParam> param_;
};
}  // namespace

std::shared_ptr<const CustomElementProvider> builtinImageProvider_iOS(std::shared_ptr<MLBuildParam> param) {
    return std::make_shared<BuiltinImageProvider>(std::move(param));
}

void configureCustomElements_iOS(RenderDocumentBuilder &builder, MarklineParam *param) {
    CustomElementRegistry registry;
    registry.registerBuiltin(CustomElementKey::image(), builtinImageProvider_iOS(builder.buildParam()));
    MarkdownExtensionOptions extensions;
    extensions.overrides.push_back({MarkdownExtensionId::LatexMathSpans, param.enableMath != NO});
    for (NSString *tag in param.allowedCustomHTMLTags)
        extensions.allowedCustomHtmlTags.push_back(ValueBridge::utf8(tag));
    for (MarklineCustomElementRegistration *entry in param.customElements) {
        const CustomElementKey key = entry.kind == MarklineCustomElementKindImage ? CustomElementKey::image()
                                     : entry.kind == MarklineCustomElementKindLaTeX
                                         ? CustomElementKey::latex()
                                         : CustomElementKey::customTag(ValueBridge::utf8(entry.tag));
        registry.registerProvider(key, std::make_shared<BusinessProvider>(entry.provider),
                                  static_cast<CustomElementStructure>(entry.structure));
        if (key.kind == CustomElementKind::Tag) extensions.allowedCustomHtmlTags.push_back(key.tag);
    }
    builder.setExtensionOptions(extensions);
    builder.setCustomElementRegistry(registry.snapshot());
}

}  // namespace md
