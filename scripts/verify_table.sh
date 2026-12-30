#!/bin/sh
set -eu
testdir=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
ts="$testdir/../src/base/thirdparty/treesitter"
tmp=$(mktemp -d)
trap 'rm -r "$tmp"' EXIT
if [ "${SANITIZE:-0}" = 1 ]; then
  build_flags="-fsanitize=address,undefined -g -O1"
else
  build_flags="-O2"
fi

build() {
  "${CC:-cc}" $build_flags -I"$ts" -I"$ts/runtime/include" -I"$src" \
    -DMARKLINE_HAS_TREE_SITTER=1 -DMARKLINE_PACK_TABLES=1 "$@"
}

python3 "$testdir/pack_tables.py" --check
for lang in cpp typescript c javascript python; do
  src="$ts/$lang/src"
  build -DMARKLINE_DENSE_TABLES=1 "-Dtree_sitter_$lang=dense_grammar" \
    -c "$src/parser.c" -o "$tmp/reference.o"
  build "-Dtree_sitter_$lang=packed_grammar" -c "$src/parser.c" -o "$tmp/packed.o"
  set -- "$testdir/verify_table.c" "$tmp/reference.o" "$tmp/packed.o"
  if [ -f "$src/scanner.c" ]; then
    set -- "$@" "$src/scanner.c"
  fi
  build "$@" -o "$tmp/test"
  printf '%s ' "$lang"
  "$tmp/test"
done
