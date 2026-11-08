#pragma once

#include "CodeSyntax.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace md { namespace thirdparty {

enum class SyntaxLanguage { JavaScript, TypeScript, Json, Python, C, Cpp };

class SyntaxTree {
public:
    explicit SyntaxTree(SyntaxLanguage language);
    ~SyntaxTree();
    SyntaxTree(const SyntaxTree&) = delete;
    SyntaxTree& operator=(const SyntaxTree&) = delete;

    std::vector<CodeBlockSyntaxCapture> parse(const std::string& code, const std::string& query);
    std::vector<CodeBlockSyntaxCapture> update(const std::string& code, const std::string& query);
    size_t parseCount() const;
    bool reusedPreviousTree() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

std::vector<CodeBlockSyntaxCapture> parseSyntax(SyntaxLanguage language, const std::string& code, const std::string& query);

}}
