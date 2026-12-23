//
//  PortableCustomContainer.h
//  Markline
//
//  Created by tsuijunxi on 12/21/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once
#include "SyntaxNode.h"
#include "PortableCustomView.h"
#include "CustomContainerSpecNode.h"

namespace md {
// Build-thread business resolver. Own all captured data; no UI/view access.
struct PortableContainerContent {
    CustomMarkdownContent markdown;
    CustomContainerLayout layout;
    std::shared_ptr<View> chrome;
    CustomContainerGeometrySink geometry;
};
using PortableContainerResolver = std::function<PortableContainerContent(
    const std::map<std::string, std::string>& attributes, const std::string& body)>;

// Business owns the opaque HTML body and explicitly supplies the Markdown slot.
// The slot is a real child in this publication, not a second RenderDocument.
class PortableCustomContainer final : public SyntaxNode {
public:
    PortableCustomContainer(const std::string& name, const std::map<std::string, std::string>& attributes,
        PortableContainerResolver resolver) : SyntaxNode(name, attributes), resolver_(std::move(resolver)) {}
    bool isCustomContainer() const override { return true; }
    SyntaxNodeType getNodeType() override { return SyntaxNodeType::SyntaxNodeTypeBlock; }
    void prepareCustomContent(const std::string& body,
        const std::function<std::shared_ptr<SyntaxNode>(const std::string&)>& parseMarkdown) override;
    std::shared_ptr<SpecNode> buildSpecNode() override;
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override { return std::make_shared<PortableCustomContainer>(*this); }
private:
    PortableContainerResolver resolver_;
    PortableContainerContent content_;
};
}

namespace md {
class RenderDocumentBuilder;
struct PortableContainerDefinition {
    std::string tag, key, region, markdown;
    LayoutInsets chromeInsets;
};
using PortableContainerDefinitions = std::shared_ptr<const std::vector<PortableContainerDefinition>>;
// Marker mounted by portable UI hosts; build/paint never allocates a native UI view.
class PortableContainerChrome final : public View {
public:
    std::string tag, key, region;
    FrameRect body;
    void* getNativeView() override { return nullptr; }
    void setX(double) override {} void setY(double) override {}
    void setSize(double w, double h, double d) override { width_=w; height_=h; depth_=d; }
    double getWidth() override { return width_; } double getHeight() override { return height_; }
    double getDepth() override { return depth_; }
    void setForegroundColor(const std::shared_ptr<Color>&) override {}
    void setBackgroundColor(const std::shared_ptr<Color>&) override {}
private: double width_=0, height_=0, depth_=0;
};
void configurePortableContainers(RenderDocumentBuilder& builder, PortableContainerDefinitions definitions, PortableCustomViewDefinitions views = {});
}
