//
//  SyntaxTree.h
//  Markline
//
//  Created by tsuijunxi on 09/21/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "CodeSyntax.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace md { namespace adapters {

enum class SyntaxLanguage { JavaScript, TypeScript, Json, Python, C, Cpp };

// Only opt in for queries confined to one translation-unit child.
// A pattern matching the root or siblings must use the full query.
enum class QueryScope { Full, IndependentDeclarations };

class SyntaxTree {
public:
    explicit SyntaxTree(SyntaxLanguage language);
    ~SyntaxTree();
    SyntaxTree(const SyntaxTree&) = delete;
    SyntaxTree& operator=(const SyntaxTree&) = delete;

    std::vector<CodeBlockSyntaxCapture> parse(const std::string& code, const std::string& query);
    std::vector<CodeBlockSyntaxCapture> update(const std::string& code, const std::string& query,
                                               QueryScope scope = QueryScope::Full,
                                               CodeHighlightWindow* window = nullptr);
    // Debug diagnostic; returns zero in Release.
    size_t parseCount() const;
    bool reusedPreviousTree() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

#if defined(MARKLINE_LAZY_GRAMMARS) && MARKLINE_LAZY_GRAMMARS
// Only call between builds on the owning worker. Other workers keep their own trees.
void clearThreadSyntaxTrees();
#endif

std::vector<CodeBlockSyntaxCapture> parseSyntax(SyntaxLanguage language, const std::string& code, const std::string& query,
                                                QueryScope scope = QueryScope::Full,
                                                CodeHighlightWindow* window = nullptr);

}}
