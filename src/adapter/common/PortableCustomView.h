//
//  PortableCustomView.h
//  Markline
//
//  Created by tsuijunxi on 12/22/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once
#include "SyntaxNode.h"
#include "View.h"
#include "CustomContentMeasure.h"

namespace md {
// Build-thread-only measurement. Host bridges must keep captured state alive for
// every document/stream rebuild; UI construction remains outside this callback.
using PortableCustomViewMeasure = std::function<ResourceSize(
    const std::map<std::string, std::string>&, const CustomContentMeasureContext&)>;

struct PortableCustomViewDefinition {
    std::string tag, key;
    double width = 0, height = 0, depth = 0;
    // When present, uses the same constraint/style contract as native adapters.
    // The fixed dimensions remain the fallback for declarations without a callback.
    PortableCustomViewMeasure measure;
};
using PortableCustomViewDefinitions = std::shared_ptr<const std::vector<PortableCustomViewDefinition>>;

// Marker only: a portable host mounts the actual UI after publication.
class PortableCustomView final : public View {
public:
    const std::string tag, key;
    const std::map<std::string, std::string> attributes;
    PortableCustomView(const PortableCustomViewDefinition& d, std::map<std::string, std::string> attributes)
        : tag(d.tag), key(d.key), attributes(std::move(attributes)), width_(d.width), height_(d.height), depth_(d.depth) {}
    void* getNativeView() override { return nullptr; }
    void setX(double) override {} void setY(double) override {}
    void setSize(double w, double h, double d) override { width_=w; height_=h; depth_=d; }
    double getWidth() override { return width_; } double getHeight() override { return height_; }
    double getDepth() override { return depth_; }
    void setForegroundColor(const std::shared_ptr<Color>&) override {}
    void setBackgroundColor(const std::shared_ptr<Color>&) override {}
private:
    double width_, height_, depth_;
};

class PortableCustomViewSyntax final : public SyntaxNode {
public:
    PortableCustomViewSyntax(const PortableCustomViewDefinition& d, const std::map<std::string,std::string>& attributes)
        : SyntaxNode(d.tag, attributes), definition_(d) {}
    bool isCustomInline() const override { return true; }
    SyntaxNodeType getNodeType() override { return SyntaxNodeType::SyntaxNodeTypeInline; }
    std::shared_ptr<SpecNode> buildSpecNode() override;
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override { return std::make_shared<PortableCustomViewSyntax>(*this); }
private:
    PortableCustomViewDefinition definition_;
};
}
