//
//  CustomSpecNode.h
//  Markline
//
//  Created by tsuijunxi on 29/7/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef CustomSpecNode_H
#define CustomSpecNode_H

#include <memory>
#include <map>
#include "SpecNode.h"
#include "View.h"


namespace md {
class CustomSpecNode : public SpecNode {
public:
    CustomSpecNode(const std::string& name, const std::map<std::string, std::string>& attributes, std::shared_ptr<View> view = {});
    ~CustomSpecNode() override = default;
    std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const override;
protected:
    
    std::shared_ptr<View> mCustomView;
    std::map<std::string, std::string> mAttributes;
    std::string mName;
};
}

#endif /* CustomSpecNode_H */
