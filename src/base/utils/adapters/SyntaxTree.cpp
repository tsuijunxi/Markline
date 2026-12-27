//
//  SyntaxTree.cpp
//  Markline
//
//  Created by tsuijunxi on 09/21/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "SyntaxTree.h"

#if defined(MARKLINE_HAS_TREE_SITTER) && MARKLINE_HAS_TREE_SITTER
#include "tree_sitter/api.h"
#include "tree-sitter-c.h"
#include "tree-sitter-cpp.h"
#include "tree-sitter-javascript.h"
#include "tree-sitter-json.h"
#include "tree-sitter-python.h"
#include "tree-sitter-typescript.h"
#endif

#include <algorithm>
#include <array>
#include <cstring>

namespace md { namespace adapters {

#if defined(MARKLINE_LAZY_GRAMMARS) && MARKLINE_LAZY_GRAMMARS
std::shared_ptr<const TSLanguage> acquireAndroidLanguage(SyntaxLanguage language);
#endif

struct SyntaxTree::Impl {
#if defined(MARKLINE_HAS_TREE_SITTER) && MARKLINE_HAS_TREE_SITTER
#if defined(MARKLINE_LAZY_GRAMMARS) && MARKLINE_LAZY_GRAMMARS
    // Released after the destructor body destroys all Tree-sitter objects.
    std::shared_ptr<const TSLanguage> grammar;
#else
    SyntaxLanguage language;
#endif
    TSParser* parser = nullptr;
    TSTree* tree = nullptr;
    TSQuery* query = nullptr;
    std::string queryText;
    std::string previousCode;
#if defined(DEBUG) && DEBUG
    size_t count = 0;
#endif
    bool reused = false;
#endif
    explicit Impl(SyntaxLanguage value)
#if defined(MARKLINE_HAS_TREE_SITTER) && MARKLINE_HAS_TREE_SITTER
#if defined(MARKLINE_LAZY_GRAMMARS) && MARKLINE_LAZY_GRAMMARS
        : grammar(acquireAndroidLanguage(value))
#else
        : language(value)
#endif
#endif
    {
#if !defined(MARKLINE_HAS_TREE_SITTER) || !MARKLINE_HAS_TREE_SITTER
        (void)value;
#endif
    }
    ~Impl() {
#if defined(MARKLINE_HAS_TREE_SITTER) && MARKLINE_HAS_TREE_SITTER
        if (query) ts_query_delete(query);
        if (tree) ts_tree_delete(tree);
        if (parser) ts_parser_delete(parser);
#endif
    }
};

#if defined(MARKLINE_HAS_TREE_SITTER) && MARKLINE_HAS_TREE_SITTER
#if !defined(MARKLINE_LAZY_GRAMMARS) || !MARKLINE_LAZY_GRAMMARS
static const TSLanguage* languageFor(SyntaxLanguage language) {
    switch (language) {
        case SyntaxLanguage::JavaScript: return tree_sitter_javascript();
        case SyntaxLanguage::TypeScript: return tree_sitter_typescript();
        case SyntaxLanguage::Json: return tree_sitter_json();
        case SyntaxLanguage::Python: return tree_sitter_python();
        case SyntaxLanguage::C: return tree_sitter_c();
        case SyntaxLanguage::Cpp: return tree_sitter_cpp();
    }
    return nullptr;
}

#endif

static TSPoint pointAt(const std::string& text, size_t byte) {
    TSPoint point = {0, 0};
    for (size_t i = 0; i < std::min(byte, text.size()); ++i) {
        if (text[i] == '\n') { ++point.row; point.column = 0; }
        else ++point.column;
    }
    return point;
}

static TSQuery* compiledQuery(TSQuery*& cachedQuery, std::string& cachedText, const TSLanguage* language, const std::string& queryText) {
    if (cachedQuery && cachedText == queryText) return cachedQuery;
    if (cachedQuery) ts_query_delete(cachedQuery);
    cachedQuery = nullptr;
    cachedText.clear();
    uint32_t errorOffset = 0;
    TSQueryError error = TSQueryErrorNone;
    cachedQuery = ts_query_new(language, queryText.data(), static_cast<uint32_t>(queryText.size()), &errorOffset, &error);
    if (cachedQuery) cachedText = queryText;
    return cachedQuery;
}

static std::vector<CodeBlockSyntaxCapture> collect(TSTree* tree, TSQuery* query) {
    std::vector<CodeBlockSyntaxCapture> result;
    if (!query) return result;
    TSQueryCursor* cursor = ts_query_cursor_new();
    ts_query_cursor_exec(cursor, query, ts_tree_root_node(tree));
    TSQueryMatch match;
    uint32_t captureIndex = 0;
    while (ts_query_cursor_next_capture(cursor, &match, &captureIndex)) {
        const TSQueryCapture& capture = match.captures[captureIndex];
        uint32_t nameLength = 0;
        const char* name = ts_query_capture_name_for_id(query, capture.index, &nameLength);
        if (!name || !nameLength) continue;
        const uint32_t start = ts_node_start_byte(capture.node);
        const uint32_t end = ts_node_end_byte(capture.node);
        if (end <= start) continue;
        result.push_back({std::string(name, nameLength), start, end});
    }
    ts_query_cursor_delete(cursor);
    std::sort(result.begin(), result.end(), [](const CodeBlockSyntaxCapture& lhs, const CodeBlockSyntaxCapture& rhs) {
        if (lhs.startByte != rhs.startByte) return lhs.startByte < rhs.startByte;
        if (lhs.endByte != rhs.endByte) return lhs.endByte < rhs.endByte;
        return lhs.captureName < rhs.captureName;
    });
    result.erase(std::unique(result.begin(), result.end(), [](const CodeBlockSyntaxCapture& lhs, const CodeBlockSyntaxCapture& rhs) {
        return lhs.startByte == rhs.startByte && lhs.endByte == rhs.endByte;
    }), result.end());
    return result;
}
#endif

SyntaxTree::SyntaxTree(SyntaxLanguage language) : impl_(std::make_unique<Impl>(language)) {}
SyntaxTree::~SyntaxTree() = default;

std::vector<CodeBlockSyntaxCapture> SyntaxTree::parse(const std::string& code, const std::string& query) {
#if defined(MARKLINE_HAS_TREE_SITTER) && MARKLINE_HAS_TREE_SITTER
#if defined(MARKLINE_LAZY_GRAMMARS) && MARKLINE_LAZY_GRAMMARS
    const auto* language = impl_->grammar.get();
#else
    const auto* language = languageFor(impl_->language);
#endif
    if (!language) return {};
    if (!impl_->parser) impl_->parser = ts_parser_new();
    if (!impl_->parser || !ts_parser_set_language(impl_->parser, language)) return {};
    if (impl_->tree) { ts_tree_delete(impl_->tree); impl_->tree = nullptr; }
    impl_->tree = ts_parser_parse_string(impl_->parser, nullptr, code.data(), static_cast<uint32_t>(code.size()));
    if (!impl_->tree) return {};
#if defined(DEBUG) && DEBUG
    ++impl_->count;
#endif
    impl_->previousCode = code;
    impl_->reused = false;
    return collect(impl_->tree, compiledQuery(impl_->query, impl_->queryText, language, query));
#else
    (void)code; (void)query;
    return {};
#endif
}

static auto& threadSyntaxTrees() {
    constexpr size_t languageCount = static_cast<size_t>(SyntaxLanguage::Cpp) + 1;
    thread_local std::array<std::unique_ptr<SyntaxTree>, languageCount> trees;
    return trees;
}

#if defined(MARKLINE_LAZY_GRAMMARS) && MARKLINE_LAZY_GRAMMARS
void clearThreadSyntaxTrees() {
    for (auto& tree : threadSyntaxTrees()) tree.reset();
}
#endif

std::vector<CodeBlockSyntaxCapture> parseSyntax(SyntaxLanguage language, const std::string& code, const std::string& query) {
    auto& trees = threadSyntaxTrees();
    const size_t index = static_cast<size_t>(language);
    if (!trees[index]) trees[index] = std::make_unique<SyntaxTree>(language);
    return trees[index]->update(code, query);
}

std::vector<CodeBlockSyntaxCapture> SyntaxTree::update(const std::string& code, const std::string& query) {
#if defined(MARKLINE_HAS_TREE_SITTER) && MARKLINE_HAS_TREE_SITTER
#if defined(MARKLINE_LAZY_GRAMMARS) && MARKLINE_LAZY_GRAMMARS
    const auto* language = impl_->grammar.get();
#else
    const auto* language = languageFor(impl_->language);
#endif
    if (!language) return {};
    if (!impl_->parser) impl_->parser = ts_parser_new();
    if (!impl_->parser || !ts_parser_set_language(impl_->parser, language)) return {};
    TSTree* oldTree = impl_->tree;
    // An empty document still owns a tree that must receive the insertion edit.
    impl_->reused = oldTree != nullptr;
    if (impl_->reused) {
        size_t prefix = 0;
        while (prefix < impl_->previousCode.size() && prefix < code.size() && impl_->previousCode[prefix] == code[prefix]) ++prefix;
        size_t suffix = 0;
        while (suffix < impl_->previousCode.size() - prefix && suffix < code.size() - prefix &&
               impl_->previousCode[impl_->previousCode.size() - suffix - 1] == code[code.size() - suffix - 1]) ++suffix;
        TSInputEdit edit;
        edit.start_byte = static_cast<uint32_t>(prefix);
        edit.old_end_byte = static_cast<uint32_t>(impl_->previousCode.size() - suffix);
        edit.new_end_byte = static_cast<uint32_t>(code.size() - suffix);
        edit.start_point = pointAt(impl_->previousCode, prefix);
        edit.old_end_point = pointAt(impl_->previousCode, edit.old_end_byte);
        edit.new_end_point = pointAt(code, edit.new_end_byte);
        ts_tree_edit(oldTree, &edit);
    }
    impl_->tree = ts_parser_parse_string(impl_->parser, oldTree, code.data(), static_cast<uint32_t>(code.size()));
    if (oldTree && oldTree != impl_->tree) ts_tree_delete(oldTree);
    if (!impl_->tree) return {};
    impl_->previousCode = code;
#if defined(DEBUG) && DEBUG
    ++impl_->count;
#endif
    return collect(impl_->tree, compiledQuery(impl_->query, impl_->queryText, language, query));
#else
    (void)code; (void)query;
    return {};
#endif
}

size_t SyntaxTree::parseCount() const {
#if defined(MARKLINE_HAS_TREE_SITTER) && MARKLINE_HAS_TREE_SITTER && defined(DEBUG) && DEBUG
    return impl_->count;
#else
    return 0;
#endif
}

bool SyntaxTree::reusedPreviousTree() const {
#if defined(MARKLINE_HAS_TREE_SITTER) && MARKLINE_HAS_TREE_SITTER
    return impl_->reused;
#else
    return false;
#endif
}

}}
