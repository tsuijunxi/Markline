//
//  CustomSyntaxNode_iOS.h
//  Markline
//
//  Created by tsuijunxi on 6/5/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MarklineParam.h"
#include "View_iOS.h"
#include "SyntaxNode.h"
#include "CustomSpecNode.h"

namespace md {
struct CustomLayoutRender {
    ViewRenderBlock _Nonnull renderBlock;
    ViewLayoutBlock _Nullable layoutBlock;
    CustomViewMeasure _Nullable measureBlock = nil;
};

class CustomSyntaxNode_iOS : public SyntaxNode  {
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override { return std::make_shared<CustomSyntaxNode_iOS>(*this); }
public:
    CustomSyntaxNode_iOS(const std::string& name, const std::map<std::string, std::string>& attributes) : SyntaxNode(name, attributes) {}
    virtual std::shared_ptr<SpecNode> buildSpecNode() override;
    bool isCustomInline() const override;
    CustomLayoutRender mLayoutRender{};
};

}
