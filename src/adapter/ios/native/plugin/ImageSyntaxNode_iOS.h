//
//  ImageSyntaxNode_iOS.h
//  Markline
//
//  Created by tsuijunxi on 18/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef ImageSyntaxNode_iOS_H
#define ImageSyntaxNode_iOS_H

#include "ImageSyntaxNode.h"
#include "CustomSpecNode.h"


namespace md {
class ImageSyntaxNode_iOS : public ImageSyntaxNode  {
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override {
        return std::make_shared<ImageSyntaxNode_iOS>(*this);
    }
public:
    ImageSyntaxNode_iOS(const std::string& name, const std::map<std::string, std::string>& attributes, const std::shared_ptr<MLBuildParam>& param) : ImageSyntaxNode(name, attributes, param) {}
    virtual std::shared_ptr<SpecNode> buildSpecNode() override;
};

class ImageSpecNode_iOS : public CustomSpecNode {
public:
    ImageSpecNode_iOS(const std::string& name, const std::map<std::string, std::string>& attributes, const std::shared_ptr<MLImageData>& imageData, const std::shared_ptr<MLBuildParam>& param);
    ~ImageSpecNode_iOS();
};

}
#endif /* ImageSyntaxNode_iOS_H */
