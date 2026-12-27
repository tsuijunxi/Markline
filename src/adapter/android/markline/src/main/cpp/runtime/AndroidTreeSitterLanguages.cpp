// Android-only entry points for the generated Tree-sitter languages.
#if defined(MARKLINE_LAZY_GRAMMARS) && MARKLINE_LAZY_GRAMMARS

#include "SyntaxTree.h"
#include <dlfcn.h>
#include <tree_sitter/api.h>

namespace md { namespace adapters {
namespace {

std::shared_ptr<const TSLanguage> loadLanguage(const char* library, const char* symbol) {
    void* handle = dlopen(library, RTLD_NOW | RTLD_LOCAL);
    if (!handle) return {};
    using Factory = const TSLanguage* (*)();
    auto factory = reinterpret_cast<Factory>(dlsym(handle, symbol));
    const auto* language = factory ? factory() : nullptr;
    if (!language) {
        dlclose(handle);
        return {};
    }
    // One loader reference per live syntax tree. The last reference may only
    // drop after that tree's query, parser, and syntax nodes are gone.
    return {language, [handle](const TSLanguage*) { dlclose(handle); }};
}

} // namespace

std::shared_ptr<const TSLanguage> acquireAndroidLanguage(SyntaxLanguage language) {
    switch (language) {
        case SyntaxLanguage::JavaScript: return loadLanguage("libmarkline_ts_javascript.so", "tree_sitter_javascript");
        case SyntaxLanguage::TypeScript: return loadLanguage("libmarkline_ts_typescript.so", "tree_sitter_typescript");
        case SyntaxLanguage::Json: return loadLanguage("libmarkline_ts_json.so", "tree_sitter_json");
        case SyntaxLanguage::Python: return loadLanguage("libmarkline_ts_python.so", "tree_sitter_python");
        case SyntaxLanguage::C: return loadLanguage("libmarkline_ts_c.so", "tree_sitter_c");
        case SyntaxLanguage::Cpp: return loadLanguage("libmarkline_ts_cpp.so", "tree_sitter_cpp");
    }
    return {};
}

}} // namespace md::adapters
#endif
