//
//  ImageSyntaxNode_Android.h
//  Markline
//
//  Created by tsuijunxi on 2026/03/24.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef ImageSyntaxNode_Android_h
#define ImageSyntaxNode_Android_h

#include "ImageSyntaxNode.h"
#include "CustomSpecNode.h"
#include <jni.h>
#include "jni_def.h"
#include "MLCustomViewGenerator.h"

namespace md {
class ImageSyntaxNode_Android : public ImageSyntaxNode {
    virtual std::shared_ptr<SpecNode> buildSpecNode() override;

protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override {
        return std::make_shared<ImageSyntaxNode_Android>(*this);
    }
public:
    ImageSyntaxNode_Android(const std::string &name, const std::map<std::string, std::string>& attributes, const std::shared_ptr<MLBuildParam>& param,
            const std::shared_ptr<MLCustomViewGenerator>& generator) : mGenerator(generator), ImageSyntaxNode(name, attributes, param) {}
    ~ImageSyntaxNode_Android();
private:
    std::shared_ptr<MLCustomViewGenerator> mGenerator;
};

class ImageSpecNode_Android : public CustomSpecNode {
public:
    ImageSpecNode_Android(const std::string& name, const std::map<std::string, std::string> &attributes, double width, double height, double depth,
            jobject jView);
    ~ImageSpecNode_Android();
};
}
#endif // ImageSyntaxNode_Android_h
