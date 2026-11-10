//
//  CustomSyntaxNode_Android.h
//  Markline
//
//  Created by tsuijunxi on 2026/03/24.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef ANDROID_CUSTOMSYNTAXNODE_ANDROID_H
#define ANDROID_CUSTOMSYNTAXNODE_ANDROID_H


#include "View_Android.h"
#include "SyntaxNode.h"
#include "CustomSpecNode.h"
#include "MLCustomViewGenerator.h"
#include <jni.h>

namespace md {
class CustomSyntaxNode_Android : public SyntaxNode {
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override {
        auto node = std::make_shared<CustomSyntaxNode_Android>(*this);
        node->hasPlatformView_ = false;
        return node;
    }
public:
    CustomSyntaxNode_Android(
            const std::string &name,
            const std::map<std::string, std::string> &attributes,
            const std::shared_ptr<MLCustomViewGenerator>& generator
    ) : mGenerator(generator), SyntaxNode(name, attributes) {}

    ~CustomSyntaxNode_Android();

    virtual std::shared_ptr<SpecNode> buildSpecNode() override;

    bool isCustomInline() const override;

private:
    std::shared_ptr<MLCustomViewGenerator> mGenerator;
    bool hasPlatformView_ = false;
};

}

#endif //ANDROID_CUSTOMSYNTAXNODE_ANDROID_H
