//
//  HtmlTagParser.h
//  Markline
//
//  Created by tsuijunxi on 12/4/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef HtmlTagParser_H
#define HtmlTagParser_H

#include "HtmlTagNodeAlias.h"
#include "CustomNodeFactory.h"
#include <string>
#include <map>

namespace md {
class HtmlTagParser final {
public:
    HtmlTagParser(const std::string& text);
    ~HtmlTagParser() = default;
    
    inline const std::string& tagName() const { return this->mTagName; }
    bool isSelfClosing() const { return mIsSelfClosing; }
    bool isEndTag() const { return this->mIsEndTag; }
    const std::map<std::string, std::string>& attributes() const { return this->mAttributes; }
    void setAttributes(const std::map<std::string, std::string>& attributes) { mAttributes = attributes; }
    std::shared_ptr<HtmlTagBaseNode> getNode();
    
    void setCustomNodeFactory(const CustomNodeFactory& factory);
    
private:
    bool mIsSelfClosing = false;
    bool mIsEndTag = false;
    std::string mText;
    std::string mTagName;
    std::map<std::string, std::string> mAttributes;
    CustomNodeFactory customNodeFactory_;
    void parseAttributes();
};

}
#endif /* HtmlTagParser_H */
