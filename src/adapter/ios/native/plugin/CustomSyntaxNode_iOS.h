//
//  CustomSyntaxNode_iOS.h
//  Markline
//
//  Created by tsuijunxi on 6/5/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MarklineCustomContent.h"
#include "View_iOS.h"
#include "SyntaxNode.h"
#include "CustomSpecNode.h"
#include "CustomContainerSpecNode.h"

namespace md {
struct CustomLayoutRender {
    ViewRenderBlock _Nonnull renderBlock;
    ViewLayoutBlock _Nullable layoutBlock;
    CustomViewMeasure _Nullable measureBlock = nil;
    bool container = false;
    MarklineContainerContentBlock _Nullable contentBlock = nil;
    MarklineContainerLayoutBlock _Nullable containerLayout = nil;
    MarklineContainerRenderBlock _Nullable containerRender = nil;
};

class CustomSyntaxNode_iOS : public SyntaxNode  {
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override { return std::make_shared<CustomSyntaxNode_iOS>(*this); }
public:
    CustomSyntaxNode_iOS(const std::string& name, const std::map<std::string, std::string>& attributes) : SyntaxNode(name, attributes) {}
    virtual std::shared_ptr<SpecNode> buildSpecNode() override;
    bool isCustomInline() const override;
    bool isCustomContainer() const override { return mLayoutRender.container; }
    SyntaxNodeType getNodeType() override { return isCustomContainer() ? SyntaxNodeType::SyntaxNodeTypeBlock : SyntaxNodeType::SyntaxNodeTypeInline; }
    void prepareCustomContent(const std::string& body,
        const std::function<std::shared_ptr<SyntaxNode>(const std::string&)>& parseMarkdown) override;
    CustomLayoutRender mLayoutRender{};
private:
    CustomMarkdownContent content_;
};

}
