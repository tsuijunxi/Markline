//
//  ImageSyntaxNode.h
//  Markline
//
//  Created by tsuijunxi on 29/7/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef ImageSyntaxNode_H
#define ImageSyntaxNode_H

#include "SpecNode.h"
#include "SyntaxNode.h"
#include "MLBuildParam.h"

namespace md {
struct MLImageData {
    std::string src;
    std::string alt;
    std::string title;
    double width;
    double height;
};

class ImageSyntaxNode : public SyntaxNode  {
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override {
        return std::make_shared<ImageSyntaxNode>(*this);
    }
public:
    ImageSyntaxNode(const std::string& name, const std::map<std::string, std::string>& attributes = {}, const std::shared_ptr<MLBuildParam>& param = {});
    
    virtual std::shared_ptr<SpecNode> buildSpecNode() override;
    std::shared_ptr<MLBuildParam> mBuildParam;

protected:
    void snapshotBuildParam(const std::shared_ptr<MLBuildParam>& param) override {
        if (param || mBuildParam) mBuildParam = std::make_shared<MLBuildParam>(param ? *param : *mBuildParam);
    }
    std::string imageSource() const;
    std::string alternativeText();
    std::shared_ptr<MLImageData> resolvedImageData(const std::string& fallbackAlt = {}) const;
    std::shared_ptr<SpecNode> buildTextFallback();
};

}
#endif /* ImageSyntaxNode_H */
