//
//  TreeSitterScriptCodeBlockProvider.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "TreeSitterScriptCodeBlockProvider.h"

#include <string>
#include <vector>

namespace md {
namespace {

const char kJavaScriptHighlightQuery[] =
    "[\"const\" \"let\" \"var\" \"function\" \"return\" "
    "\"if\" \"else\" \"for\" \"while\" \"class\" "
    "\"new\" \"import\" \"from\" \"export\" "
    "\"async\" \"await\"] @keyword\n"
    "(comment) @comment\n"
    "[(string) (template_string)] @string\n"
    "(regex) @string.special\n"
    "(number) @number\n"
    "(call_expression function: (identifier) @function)\n"
    "(property_identifier) @property\n"
    "(true) @constant.builtin\n"
    "(false) @constant.builtin\n"
    "(null) @constant.builtin\n";

const char kTypeScriptHighlightQuery[] =
    "[\"const\" \"let\" \"var\" \"function\" \"return\" "
    "\"if\" \"else\" \"for\" \"while\" \"class\" "
    "\"new\" \"import\" \"from\" \"export\" "
    "\"async\" \"await\" \"interface\" \"type\" "
    "\"public\" \"private\" \"protected\"] @keyword\n"
    "(comment) @comment\n"
    "[(string) (template_string)] @string\n"
    "(number) @number\n"
    "(call_expression function: (identifier) @function)\n"
    "(property_identifier) @property\n"
    "(type_identifier) @type\n"
    "(predefined_type) @type.builtin\n"
    "(true) @constant.builtin\n"
    "(false) @constant.builtin\n"
    "(null) @constant.builtin\n";

}

std::vector<CodeBlockSyntaxCapture> TreeSitterScriptCodeBlockProvider::captures(const std::string& language, const std::string& code) {
    if (language == "javascript") {
        return adapters::parseSyntax(adapters::SyntaxLanguage::JavaScript, code, kJavaScriptHighlightQuery);
    }
    if (language == "typescript") {
        return adapters::parseSyntax(adapters::SyntaxLanguage::TypeScript, code, kTypeScriptHighlightQuery);
    }
    return {};
}


TreeSitterScriptSession::TreeSitterScriptSession(const std::string& language) : language_(language) {
    const auto syntaxLanguage = language == "typescript" ? adapters::SyntaxLanguage::TypeScript : adapters::SyntaxLanguage::JavaScript;
    syntaxTree_ = std::make_unique<adapters::SyntaxTree>(syntaxLanguage);
}

TreeSitterScriptSession::~TreeSitterScriptSession() = default;

size_t TreeSitterScriptSession::parseCount() const { return syntaxTree_->parseCount(); }

std::vector<CodeBlockSyntaxCapture> TreeSitterScriptSession::update(const std::string& code) {
    if (language_ != "javascript" && language_ != "typescript") return {};
    const std::string query = language_ == "typescript" ? kTypeScriptHighlightQuery : kJavaScriptHighlightQuery;
    auto captures = syntaxTree_->update(code, query);
    reusedPreviousTree_ = syntaxTree_->reusedPreviousTree();
    return captures;
}

}
