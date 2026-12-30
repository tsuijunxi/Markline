#pragma once

#include "CustomElementRegistry.h"
#include "MLBuildParam.h"
#include <jni.h>
#include <map>
#include <memory>
#include <mutex>

namespace md {
class RenderDocumentBuilder;
/// Owns a JNI reference to one immutable provider configuration. Native handle
/// closure does not invalidate providers retained by an already built document.
class MLCustomViewGenerator final : public std::enable_shared_from_this<MLCustomViewGenerator> {
public:
    explicit MLCustomViewGenerator(jobject globalManager);
    ~MLCustomViewGenerator();
    void registerElement(CustomElementKey key, CustomElementStructure structure, bool concurrent, bool reuseFormula);
    std::shared_ptr<const CustomElementRegistrySnapshot> snapshot(const std::shared_ptr<MLBuildParam>& parameters);
    CustomElementDeclaration declare(const CustomElementRequest& request) const;
    CustomElementPreparation prepare(const CustomElementRequest& request, const CustomElementLayoutContext& context) const;
    std::shared_ptr<View> builtinImage(const std::map<std::string, std::string>& attributes, double width, double height) const;
    std::vector<std::string> allowedTags() const;
    void configureAppearance(RenderDocumentBuilder& builder) const;

private:
    struct Registration { CustomElementStructure structure; bool concurrent; bool reuseFormula; };
    jobject manager_ = nullptr;
    mutable std::mutex mutex_;
    std::map<CustomElementKey, Registration> registrations_;
};
}
