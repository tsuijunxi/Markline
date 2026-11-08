# Markline Tree-sitter Optional Layer

This directory contains the pinned sources used by the optional
`Markline/SyntaxHighlighting` CocoaPods subspec and the Android
`MARKLINE_ENABLE_TREE_SITTER` CMake option.

- Tree-sitter runtime: `0.26.13`
- JSON grammar: `tree-sitter-json 0.24.8`
- JavaScript grammar: `tree-sitter-javascript 0.25.0`
- TypeScript grammar: `tree-sitter-typescript 0.23.2`
- Python grammar: `tree-sitter-python 0.25.0`
- C grammar: `tree-sitter-c 0.24.2`
- C++ grammar: `tree-sitter-cpp 0.23.4`
- License: MIT; see each vendored grammar directory

The runtime is compiled through `runtime/src/lib.c`, which aggregates its
implementation units. Do not add the other runtime `.c` files separately or the
link will contain duplicate symbols. The grammar providers emit parser-neutral byte captures. JavaScript, TypeScript, Python, and C++ external scanners are compiled with
their generated parser sources.
`TreeSitterScriptSession` applies byte/point edits and reuses the previous tree
for incremental updates. Markline remains responsible for source mapping, layout, render
gaps, selection, copy, and pointer/touch events.
