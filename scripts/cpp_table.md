# Bitmap parse tables for Markline

The bundled iOS, Android and HarmonyOS grammars for C++, TypeScript, C, JavaScript and Python
enable this layout by default when built with MARKLINE_HAS_TREE_SITTER=1.
The iOS target macro covers both simulator and device builds. JSON keeps the upstream table. Other platforms
keep the upstream layout unless MARKLINE_PACK_TABLES is defined.

Build and ship the grammar libraries with the matching Markline runtime.
A null parse_table identifies the private layout. After the existing
small_parse_table_map offsets come pairs of 32-bit words containing a bitmap
and a 16-bit-value index for each group of 32 symbols. Nonzero values follow
the directory, two per word, low half first. Blocks with the same sequence of
nonzero values share their storage. Small-state encoding is unchanged.

Do not load packed grammars with upstream Tree-sitter, an older runtime, or
the Row Displacement experiment. Define MARKLINE_DENSE_TABLES when building
the grammars to restore upstream tables. The C++-specific switches
MARKLINE_PACK_CPP_TABLE and MARKLINE_DENSE_CPP_TABLE are still supported.
The bundled runtime accepts both standard and packed grammars.

## Updating grammars

Retain the conditional dense table, generated include and parse_table
initializer when updating each parser.c. The generator reads the pinned
upstream formats from the dense table, including STATE(n) row headers.
The .inc files are checked in. No generator runs at app startup or build time.

From the Markline root run

    python3 scripts/pack_tables.py
    python3 scripts/pack_tables.py --check
    sh scripts/verify_table.sh
    SANITIZE=1 sh scripts/verify_table.sh

Use --language typescript to select a single grammar. The old
scripts/pack_cpp_table.py entry point defaults to C++ alone. The verifier
compiles a dense and a packed copy of each grammar against the same runtime,
then compares every state/symbol lookup and lookahead enumeration.
