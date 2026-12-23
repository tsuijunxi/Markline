//
//  PortableCustomContainer.cpp
//  Markline
//
//  Created by tsuijunxi on 12/21/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "PortableCustomContainer.h"
#include <stdexcept>

namespace md {
void PortableCustomContainer::prepareCustomContent(const std::string& body,
    const std::function<std::shared_ptr<SyntaxNode>(const std::string&)>& parseMarkdown) {
    if (!resolver_) throw std::invalid_argument("missing business container resolver");
    content_ = resolver_(mAttributes, body);
    if (content_.markdown.identifier.empty() || !content_.layout || !content_.chrome)
        throw std::invalid_argument("business container needs a Markdown identity, layout and chrome attachment");
    auto parsed = parseMarkdown(content_.markdown.source);
    if (!parsed) throw std::invalid_argument("invalid business Markdown content");
    replaceChildren(parsed->mChildren);
}
std::shared_ptr<SpecNode> PortableCustomContainer::buildSpecNode() {
    auto source = std::make_shared<MarkdownRegionSource>();
    source->identifier = stableNodeId() + "/" + content_.markdown.identifier;
    source->source = content_.markdown.source; source->ownerRange = mSourceRange;
    if (const auto chrome=std::dynamic_pointer_cast<PortableContainerChrome>(content_.chrome)) chrome->region=source->identifier;
    std::vector<std::shared_ptr<SpecNode>> children;
    children.reserve(mChildren.size());
    for (const auto& child : mChildren) if (child) children.push_back(child->buildSpecNode());
    return bindSpecNode(std::make_shared<CustomContainerSpecNode>(std::move(children), content_.chrome,
        std::move(source), content_.layout, content_.geometry));
}
}

#include "RenderDocumentBuilder.h"
#include "MLBuildParam.h"
namespace md {
void configurePortableContainers(RenderDocumentBuilder& builder, PortableContainerDefinitions definitions, PortableCustomViewDefinitions views) {
    if ((!definitions || definitions->empty()) && (!views || views->empty())) return;
    if (!definitions) definitions = std::make_shared<const std::vector<PortableContainerDefinition>>();
    if (!views) views = std::make_shared<const std::vector<PortableCustomViewDefinition>>();
    for (const auto& container : *definitions) for (const auto& view : *views)
        if (container.tag==view.tag && container.key==view.key) throw std::invalid_argument("duplicate custom content tag/id");
    MarkdownExtensionOptions options;
    options.overrides.push_back({MarkdownExtensionId::LatexMathSpans, builder.buildParam()->enableMath});
    for (const auto& definition : *definitions) options.allowedCustomHtmlTags.push_back(definition.tag);
    for (const auto& view : *views) options.allowedCustomHtmlTags.push_back(view.tag);
    builder.setExtensionOptions(options);
    builder.setCustomNodeFactory([definitions, views](const std::string& name, const std::map<std::string,std::string>& attributes) -> std::shared_ptr<SyntaxNode> {
        for (const auto& definition : *definitions) {
            const auto id = attributes.find("id");
            if (definition.tag != name || id == attributes.end() || id->second != definition.key) continue;
            return std::make_shared<PortableCustomContainer>(name, attributes,
                [definitions, name](const std::map<std::string,std::string>& attrs, const std::string&) {
                    const auto id = attrs.find("id");
                    for (const auto& definition : *definitions) {
                        if (definition.tag != name || id == attrs.end() || definition.key != id->second) continue;
                        auto chrome = std::make_shared<PortableContainerChrome>();
                        chrome->tag=definition.tag; chrome->key=definition.key; chrome->region=definition.region;
                        PortableContainerContent content; content.markdown={definition.region,definition.markdown}; content.chrome=chrome;
                        const auto insets=definition.chromeInsets;
                        content.layout=[insets](const CustomContainerLayoutContext& context) {
                            const double width=context.maxWidth-insets.left-insets.right;
                            const double height=context.measureMarkdown(width);
                            return CustomContainerGeometry{{insets.left,insets.top,width,height},insets.top+height+insets.bottom};
                        };
                        content.geometry=[chrome](const FrameRect& body) { chrome->body=body; };
                        return content;
                    }
                    throw std::invalid_argument("missing business container declaration for tag/id");
                });
        }
        const auto id = attributes.find("id");
        for (const auto& view : *views) {
            if (view.tag == name && ((id == attributes.end() && view.key.empty()) || (id != attributes.end() && view.key == id->second)))
                return std::make_shared<PortableCustomViewSyntax>(view, attributes);
        }
        for (const auto& definition : *definitions) if (definition.tag == name) throw std::invalid_argument("missing business container declaration for tag/id");
        for (const auto& view : *views) if (view.tag == name) throw std::invalid_argument("missing custom view declaration for tag/id");
        return nullptr;
    });
}
}
