//
//  HtmlTagParser.cpp
//  Markline
//
//  Created by tsuijunxi on 12/4/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "HtmlTagParser.h"
#include <string>
#include <cctype>
#include <algorithm>
#include "StringHash.h"

#include "HrSyntaxNode.h"
#include "ULineSyntaxNode.h"
#include "HrefSyntaxNode.h"
#include "ImageSyntaxNode.h"
#include "DelSyntaxNode.h"
#include "TableSyntaxNode.h"
#include "TheadSyntaxNode.h"
#include "TbodySyntaxNode.h"
#include "ThSyntaxNode.h"
#include "TrSyntaxNode.h"
#include "TdSyntaxNode.h"
#include "BoldSyntaxNode.h"
#include "ItalicSyntaxNode.h"
#include "UlSyntaxNode.h"
#include "OlSyntaxNode.h"
#include "LiSyntaxNode.h"
#include "HtmlTagSubSyntaxNode.h"
#include "HtmlTagSupSyntaxNode.h"
#include "HxxSyntaxNode.h"
#include "BrSyntaxNode.h"

namespace md {

HtmlTagParser::HtmlTagParser(const std::string& text) : mText(text) {
    size_t cursor = 0;
    while (cursor < text.size() && std::isspace(static_cast<unsigned char>(text[cursor]))) ++cursor;
    if (cursor >= text.size() || text[cursor] != '<') return;
    ++cursor;
    while (cursor < text.size() && std::isspace(static_cast<unsigned char>(text[cursor]))) ++cursor;
    if (cursor < text.size() && text[cursor] == '/') {
        mIsEndTag = true;
        ++cursor;
    }
    while (cursor < text.size() && std::isspace(static_cast<unsigned char>(text[cursor]))) ++cursor;

    const size_t nameStart = cursor;
    while (cursor < text.size()) {
        const unsigned char value = static_cast<unsigned char>(text[cursor]);
        if (!std::isalnum(value) && text[cursor] != '-' && text[cursor] != '_') break;
        ++cursor;
    }
    mTagName = text.substr(nameStart, cursor - nameStart);
    std::transform(mTagName.begin(), mTagName.end(), mTagName.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });

    size_t trailing = text.find_last_not_of(" \t\r\n");
    if (trailing != std::string::npos && text[trailing] == '>' && trailing > 0) {
        trailing = text.find_last_not_of(" \t\r\n", trailing - 1);
    }
    mIsSelfClosing = mTagName == "br" || mTagName == "hr" || mTagName == "img" || (trailing != std::string::npos && text[trailing] == '/');
    if (!mIsEndTag && !mTagName.empty()) parseAttributes();
}

void HtmlTagParser::parseAttributes()  {
    size_t cursor = mText.find('<');
    if (cursor == std::string::npos) return;
    ++cursor;
    while (cursor < mText.size() && std::isspace(static_cast<unsigned char>(mText[cursor]))) ++cursor;
    while (cursor < mText.size()) {
        const unsigned char value = static_cast<unsigned char>(mText[cursor]);
        if (!std::isalnum(value) && mText[cursor] != '-' && mText[cursor] != '_') break;
        ++cursor;
    }

    while (cursor < mText.size()) {
        while (cursor < mText.size() && std::isspace(static_cast<unsigned char>(mText[cursor]))) ++cursor;
        if (cursor >= mText.size() || mText[cursor] == '>' || mText[cursor] == '/') break;
        if (!std::isalnum(static_cast<unsigned char>(mText[cursor]))) {
            ++cursor;
            continue;
        }

        const size_t keyStart = cursor;
        while (cursor < mText.size()) {
            const unsigned char value = static_cast<unsigned char>(mText[cursor]);
            if (!std::isalnum(value) && mText[cursor] != '-' && mText[cursor] != '_') break;
            ++cursor;
        }
        std::string key = mText.substr(keyStart, cursor - keyStart);
        std::transform(key.begin(), key.end(), key.begin(), [](unsigned char ch) {
            return static_cast<char>(std::tolower(ch));
        });
        while (cursor < mText.size() && std::isspace(static_cast<unsigned char>(mText[cursor]))) ++cursor;

        std::string value;
        if (cursor < mText.size() && mText[cursor] == '=') {
            ++cursor;
            while (cursor < mText.size() && std::isspace(static_cast<unsigned char>(mText[cursor]))) ++cursor;
            if (cursor < mText.size() && (mText[cursor] == '"' || mText[cursor] == '\'')) {
                const char quote = mText[cursor++];
                const size_t valueStart = cursor;
                while (cursor < mText.size() && mText[cursor] != quote && mText[cursor] != '>') ++cursor;
                value = mText.substr(valueStart, cursor - valueStart);
                if (cursor < mText.size() && mText[cursor] == quote) ++cursor;
            } else {
                const size_t valueStart = cursor;
                while (cursor < mText.size() && !std::isspace(static_cast<unsigned char>(mText[cursor])) && mText[cursor] != '>') ++cursor;
                value = mText.substr(valueStart, cursor - valueStart);
            }
            const size_t first = value.find_first_not_of(" \t\r\n");
            const size_t last = value.find_last_not_of(" \t\r\n");
            value = first == std::string::npos ? std::string() : value.substr(first, last - first + 1);
        }
        mAttributes[key] = value;
    }
}

void HtmlTagParser::setCustomNodeFactory(const CustomNodeFactory& factory) {
    customNodeFactory_ = factory;
}

std::shared_ptr<HtmlTagBaseNode> HtmlTagParser::getNode() {
    std::shared_ptr<HtmlTagBaseNode> node = nullptr;
    if (customNodeFactory_) {
        node = customNodeFactory_(mTagName, mAttributes);
        if (node != nullptr) return node;
    }
    
    switch (H(mTagName.c_str())) {
        case U("h1"):
        case U("h2"):
        case U("h3"):
        case U("h4"):
        case U("h5"):
        case U("h6"): {
            std::string level = mTagName.substr(1);
            mAttributes["level"] = level;
            node = std::make_shared<HtmlTagHxxNode>(mTagName, mAttributes);
            break;
        }
           
        case U("br"):
            node = std::make_shared<HtmlTagBrNode>(mTagName, mAttributes);
            break;
        case U("hr"):
            node = std::make_shared<HtmlTagHrNode>(mTagName, mAttributes);
            break;
        case U("b"):
            node = std::make_shared<HtmlTagBoldNode>(mTagName, mAttributes);
            break;
        case U("em"):
        case U("i"):
            node = std::make_shared<HtmlTagItalicNode>(mTagName, mAttributes);
            break;
        case U("u"):
            node = std::make_shared<HtmlTagULineNode>(mTagName, mAttributes);
            break;
        case U("del"):
        case U("sout"):
            node = std::make_shared<HtmlTagDelNode>(mTagName, mAttributes);
            break;
        case U("sub"):
            node = std::make_shared<HtmlTagSubSyntaxNode>(mTagName, mAttributes);
            break;
        case U("sup"):
            node = std::make_shared<HtmlTagSupSyntaxNode>(mTagName, mAttributes);
            break;
        case U("a"):
            node = std::make_shared<HrefSyntaxNode>(mTagName, mAttributes);
            break;
        case U("img"):
            node = std::make_shared<ImageSyntaxNode>(mTagName, mAttributes);
            break;
        case U("ul"):
            node = std::make_shared<HtmlTagUlNode>(mTagName, mAttributes);
            break;
        case U("ol"):
            node = std::make_shared<OlSyntaxNode>(mTagName, mAttributes);
            break;
        case U("li"):
            node = std::make_shared<HtmlTagLiNode>(mTagName, mAttributes);
            break;
        case U("table"):
            node = std::make_shared<HtmlTagTableNode>(mTagName, mAttributes);
            break;
        case U("thead"):
            node = std::make_shared<HtmlTagTheadNode>(mTagName, mAttributes);
            break;
        case U("tbody"):
            node = std::make_shared<HtmlTagTbodyNode>(mTagName, mAttributes);
            break;
        case U("tr"):
            node = std::make_shared<HtmlTagTrNode>(mTagName, mAttributes);
            break;
        case U("th"):
            node = std::make_shared<HtmlTagThNode>(mTagName, mAttributes);
            break;
        case U("td"):
            node = std::make_shared<HtmlTagTdNode>(mTagName, mAttributes);
            break;
        default:
            node = std::make_shared<HtmlTagBaseNode>(mTagName, mAttributes);
            break;
    }
    return node;
}

} // namespace md
