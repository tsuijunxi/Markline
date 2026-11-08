#pragma once

#include "CodeSyntaxHighlighter.h"
#include "SyntaxTree.h"
#include <memory>
#include <string>
#include <vector>

namespace md {

class TreeSitterScriptCodeBlockProvider final {
public:
    static std::vector<CodeBlockSyntaxCapture> captures(const std::string& language, const std::string& code);
};

class TreeSitterScriptSession {
public:
    explicit TreeSitterScriptSession(const std::string& language);
    ~TreeSitterScriptSession();

    TreeSitterScriptSession(const TreeSitterScriptSession&) = delete;
    TreeSitterScriptSession& operator=(const TreeSitterScriptSession&) = delete;

    std::vector<CodeBlockSyntaxCapture> update(const std::string& code);
    bool reusedPreviousTree() const { return reusedPreviousTree_; }
    size_t parseCount() const { return parseCount_; }

private:
    std::string language_;
    std::unique_ptr<thirdparty::SyntaxTree> syntaxTree_;
    bool reusedPreviousTree_ = false;
    size_t parseCount_ = 0;
};

}
