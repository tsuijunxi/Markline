#pragma once

#include "CustomElementRegistry.h"
#include "SyntaxNode.h"

namespace md {

/// Keeps the registry snapshot through AST clones and width/resource rebuilds.
/// Requests are materialized after parsing, so formula bodies and source ranges
/// are complete before the provider is invoked.
class CustomElementSyntaxNode final : public SyntaxNode {
   public:
    CustomElementSyntaxNode(std::shared_ptr<const CustomElementRegistrySnapshot> registry,
                            CustomElementRequest request);

    bool isCustomInline() const override;
    bool isCustomContainer() const override;
    SyntaxNodeType getNodeType() override;
    std::shared_ptr<SpecNode> buildSpecNode() override;
    void prepareCustomContent(
        const std::string& body,
        const std::function<std::shared_ptr<SyntaxNode>(const std::string&)>& parseMarkdown) override;

   protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override {
        return std::make_shared<CustomElementSyntaxNode>(*this);
    }

   private:
    CustomElementRequest request() const;
    std::shared_ptr<const CustomElementRegistrySnapshot> registry_;
    CustomElementRequest input_;
    ResolvedCustomElement container_;
};

}  // namespace md
