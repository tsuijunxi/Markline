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
#include <cstdlib>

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
    // Tree edits need the preceding bytes. Use the block's immutable string
    // when available, never the enclosing publication or a second text copy.
    std::string previousCode;
    std::shared_ptr<const std::string> highlightedText;
    std::vector<CodeBlockSyntaxCapture> previousCaptures;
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

static TSPoint pointAt(const std::string& text, size_t byte, size_t from = 0, TSPoint point = {0, 0}) {
    for (size_t i = from; i < std::min(byte, text.size()); ++i) {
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

// A textual append may reinterpret earlier code (comments, templates,
// incomplete declarations). Keep only unedited, syntactically unchanged
// top-level declarations. Never cut through an enclosing query pattern.
static uint32_t unchangedDeclarations(TSTree* oldTree, TSTree* tree, uint32_t editStart) {
    const TSNode oldRoot = ts_tree_root_node(oldTree);
    const TSNode root = ts_tree_root_node(tree);
    if (ts_node_symbol(oldRoot) != ts_node_symbol(root) ||
        std::strcmp(ts_node_type(root), "translation_unit") != 0) return 0;
    uint32_t count = 0;
    TSRange* ranges = ts_tree_get_changed_ranges(oldTree, tree, &count);
    if (count) editStart = std::min(editStart, ranges[0].start_byte);
    std::free(ranges);
    if (!editStart) return 0;
    // Back up at least one byte, even for an edit at EOF. A token still
    // being typed need not produce any structural change in Tree-sitter.
    const auto child = ts_node_first_child_for_byte(root, editStart - 1);
    const auto oldChild = ts_node_first_child_for_byte(oldRoot, editStart - 1);
    if (ts_node_is_null(child) || ts_node_is_null(oldChild) ||
        ts_node_start_byte(child) != ts_node_start_byte(oldChild)) return 0;
    return std::min(ts_node_start_byte(child), editStart - 1);
}

static std::vector<CodeBlockSyntaxCapture> collect(TSTree* tree, TSQuery* query,
                                                   std::vector<CodeBlockSyntaxCapture> result = {}, uint32_t startByte = 0) {
    if (!query) return {};
    TSQueryCursor* cursor = ts_query_cursor_new();
    if (startByte) {
        ts_query_cursor_set_byte_range(cursor, startByte, UINT32_MAX);
        const auto first = std::lower_bound(result.begin(), result.end(), startByte,
            [](const CodeBlockSyntaxCapture& item, uint32_t start) { return item.startByte < start; });
        result.erase(first, result.end());
    } else {
        result.clear();
    }
    const auto retained = result.size();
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
    std::sort(result.begin() + retained, result.end(), [](const CodeBlockSyntaxCapture& lhs, const CodeBlockSyntaxCapture& rhs) {
        if (lhs.startByte != rhs.startByte) return lhs.startByte < rhs.startByte;
        if (lhs.endByte != rhs.endByte) return lhs.endByte < rhs.endByte;
        return lhs.captureName < rhs.captureName;
    });
    result.erase(std::unique(result.begin() + retained, result.end(), [](const CodeBlockSyntaxCapture& lhs, const CodeBlockSyntaxCapture& rhs) {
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
    impl_->previousCaptures.clear();
    impl_->highlightedText.reset();
    impl_->reused = false;
    return collect(impl_->tree, compiledQuery(impl_->query, impl_->queryText, language, query));
#else
    (void)code; (void)query;
    return {};
#endif
}

namespace {
constexpr size_t languageCount = static_cast<size_t>(SyntaxLanguage::Cpp) + 1;

#if defined(MARKLINE_LAZY_GRAMMARS) && MARKLINE_LAZY_GRAMMARS
// Keep incremental parsing for the active language. A frozen capture contains
// only UTF-8 offsets and owned names, so it never pins the parser or its DSO.
struct FrozenCaptures {
    std::string code;
    std::string query;
    std::vector<CodeBlockSyntaxCapture> captures;
};

struct ThreadHighlightState {
    size_t active = languageCount;
    std::unique_ptr<SyntaxTree> tree;
    std::array<FrozenCaptures, languageCount> frozen;
};

ThreadHighlightState& threadHighlights() {
    thread_local ThreadHighlightState state;
    return state;
}
#endif
} // namespace

#if defined(MARKLINE_LAZY_GRAMMARS) && MARKLINE_LAZY_GRAMMARS
void clearThreadSyntaxTrees() {
    threadHighlights() = ThreadHighlightState{};
}
#endif

std::vector<CodeBlockSyntaxCapture> parseSyntax(SyntaxLanguage language, const std::string& code, const std::string& query, QueryScope scope,
                                                    CodeHighlightWindow* window) {
    if (window) window->prefixReused = false;
    const size_t index = static_cast<size_t>(language);
#if defined(MARKLINE_LAZY_GRAMMARS) && MARKLINE_LAZY_GRAMMARS
    auto& state = threadHighlights();
    auto& saved = state.frozen[index];
    if (!saved.captures.empty() && saved.code == code && saved.query == query) return saved.captures;
    if (!state.tree || state.active != index) {
        // Release the previous grammar before mapping the next one.
        state.tree.reset();
        state.tree = std::make_unique<SyntaxTree>(language);
        state.active = index;
    }
    auto result = state.tree->update(code, query, scope, window);
    // Bound retained data even for generated files or pathological captures.
    // Empty results can also mean a missing language or a failed query.
    if ((!window || !window->prefixReused) && !result.empty() && code.size() <= 8192 &&
        query.size() <= 8192 && result.size() <= 256) {
        saved = FrozenCaptures{code, query, result};
    }
    return result;
#else
    thread_local std::array<std::unique_ptr<SyntaxTree>, languageCount> trees;
    if (!trees[index]) trees[index] = std::make_unique<SyntaxTree>(language);
    return trees[index]->update(code, query, scope, window);
#endif
}

std::vector<CodeBlockSyntaxCapture> SyntaxTree::update(const std::string& code, const std::string& query, QueryScope scope,
                                                    CodeHighlightWindow* window) {
    if (window) window->prefixReused = false;
#if defined(MARKLINE_HAS_TREE_SITTER) && MARKLINE_HAS_TREE_SITTER
#if defined(MARKLINE_LAZY_GRAMMARS) && MARKLINE_LAZY_GRAMMARS
    const auto* language = impl_->grammar.get();
#else
    const auto* language = languageFor(impl_->language);
#endif
    if (!language) return {};
    if (!impl_->parser) impl_->parser = ts_parser_new();
    if (!impl_->parser || !ts_parser_set_language(impl_->parser, language)) return {};
    const bool ownedText = window && window->currentText.get() == &code;
    const bool fromPublishedLines = ownedText && window->previousText &&
        window->byteOffset && window->lineOffset && window->byteOffset <= code.size() &&
        code[window->byteOffset - 1] == '\n' && impl_->highlightedText == window->previousText;
    const auto& before = impl_->highlightedText ? *impl_->highlightedText : impl_->previousCode;
    TSTree* oldTree = impl_->tree;
    // An empty document still owns a tree that must receive the insertion edit.
    impl_->reused = oldTree != nullptr;
    size_t prefix = 0;
    if (impl_->reused) {
        while (prefix < before.size() && prefix < code.size() && before[prefix] == code[prefix]) ++prefix;
        size_t suffix = 0;
        while (suffix < before.size() - prefix && suffix < code.size() - prefix &&
               before[before.size() - suffix - 1] == code[code.size() - suffix - 1]) ++suffix;
        TSInputEdit edit;
        edit.start_byte = static_cast<uint32_t>(prefix);
        edit.old_end_byte = static_cast<uint32_t>(before.size() - suffix);
        edit.new_end_byte = static_cast<uint32_t>(code.size() - suffix);
        // The caller supplied a complete page ending at a newline. Use its
        // absolute row as a checkpoint only after checking the byte prefix.
        edit.start_point = fromPublishedLines && prefix >= window->byteOffset && window->lineOffset <= UINT32_MAX
            ? pointAt(before, prefix, window->byteOffset, TSPoint{static_cast<uint32_t>(window->lineOffset), 0})
            : pointAt(before, prefix);
        edit.old_end_point = pointAt(before, edit.old_end_byte, prefix, edit.start_point);
        edit.new_end_point = pointAt(code, edit.new_end_byte, prefix, edit.start_point);
        ts_tree_edit(oldTree, &edit);
    }
    impl_->tree = ts_parser_parse_string(impl_->parser, oldTree, code.data(), static_cast<uint32_t>(code.size()));
    std::vector<CodeBlockSyntaxCapture> captures;
    captures.swap(impl_->previousCaptures);
    uint32_t start = 0;
    // md4c may replace a synthetic final newline when a partial line grows.
    const bool growing = prefix && code.size() >= before.size() &&
        (prefix == before.size() ||
         (prefix + 1 == before.size() && before.back() == '\n'));
    if (growing && oldTree && impl_->tree && (fromPublishedLines || !captures.empty()) && scope == QueryScope::IndependentDeclarations &&
        impl_->query && query == impl_->queryText && prefix <= UINT32_MAX) {
        // A trailing newline has no named child in the old tree. Locate the
        // last actual declaration and requery it too, including any construct
        // that changed earlier according to Tree-sitter.
        size_t anchor = prefix;
        while (anchor && (code[anchor - 1] == '\n' || code[anchor - 1] == '\r' ||
                          code[anchor - 1] == ' ' || code[anchor - 1] == '\t')) --anchor;
        start = unchangedDeclarations(oldTree, impl_->tree, static_cast<uint32_t>(anchor));
    }
    if (oldTree && oldTree != impl_->tree) ts_tree_delete(oldTree);
    if (!impl_->tree) return {};
    if (ownedText) {
        impl_->highlightedText = window->currentText;
        if (!impl_->previousCode.empty()) std::string().swap(impl_->previousCode);
    } else {
        impl_->highlightedText.reset();
        impl_->previousCode = code;
    }
#if defined(DEBUG) && DEBUG
    ++impl_->count;
#endif
    auto* pattern = compiledQuery(impl_->query, impl_->queryText, language, query);
    if (!pattern) return {};
    const bool suffixOnly = fromPublishedLines && start >= window->byteOffset;
    // Retained rows already hold the complete highlighting of the prefix.
    // This remains valid even beyond the capture cache limit. Query from the
    // page boundary so the mutable lines before the last edit are included.
    const auto cachedStart = captures.empty() ? 0 : start;
    auto result = suffixOnly
        ? collect(impl_->tree, pattern, {}, static_cast<uint32_t>(window->byteOffset))
        : collect(impl_->tree, pattern, std::move(captures), cachedStart);
    if (ownedText) window->prefixReused = suffixOnly;
    // Partial captures must never be returned to a later full-document caller.
    if (suffixOnly) return result;
    // Limit extra storage per worker and language. Never pin a document.
    constexpr size_t maxCachedCaptures = 2048;
    if (scope == QueryScope::IndependentDeclarations && result.size() <= maxCachedCaptures)
        impl_->previousCaptures = result;
    return result;
#else
    (void)code; (void)query; (void)scope;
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
