#!/bin/bash

#
#  ci_portable.sh
#  Markline
#
#  Created by tsuijunxi on 12/24/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
#

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ARTIFACTS_ROOT="${MARKLINE_CI_ARTIFACTS_DIR:-$ROOT/artifacts/portable}"
mkdir -p "$ARTIFACTS_ROOT"
ARTIFACTS_ROOT="$(cd "$ARTIFACTS_ROOT" && pwd)"
ARTIFACTS_DIR="$(mktemp -d "$ARTIFACTS_ROOT/run.XXXXXX")"
BUILD_DIR="${MARKLINE_PORTABLE_BUILD_DIR:-$ARTIFACTS_DIR/build}"
CMAKE="${CMAKE_BIN:-cmake}"
CTEST="${CTEST_BIN:-ctest}"
case "$(uname -s)" in
    Darwin) DEFAULT_FONT="/System/Library/Fonts/Supplemental/Arial.ttf" ;;
    Linux) DEFAULT_FONT="/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf" ;;
    *) echo "Portable host gate requires macOS or Linux" >&2; exit 1 ;;
esac
export MARKLINE_TEST_FALLBACK_FONT="${MARKLINE_TEST_FALLBACK_FONT:-$DEFAULT_FONT}"
test -f "$MARKLINE_TEST_FALLBACK_FONT"
echo "Portable host logs: $ARTIFACTS_DIR"
"$CMAKE" -S "$ROOT/src/adapter/common" -B "$BUILD_DIR" \
    -DCMAKE_BUILD_TYPE=Release -DMARKLINE_BUILD_PORTABLE_TESTS=ON \
    "-DMARKLINE_TEST_FALLBACK_FONT=$MARKLINE_TEST_FALLBACK_FONT" \
    2>&1 | tee "$ARTIFACTS_DIR/configure.log"
"$CMAKE" --build "$BUILD_DIR" --parallel "${MARKLINE_BUILD_JOBS:-2}" \
    2>&1 | tee "$ARTIFACTS_DIR/build.log"
BUILD_DIR="$(cd "$BUILD_DIR" && pwd)"
(cd "$BUILD_DIR" && "$CTEST" --output-on-failure) 2>&1 | tee "$ARTIFACTS_DIR/ctest.log"

# This exercises the real Native API bridge on the host, not ArkUI or a HAR.
NODE_INCLUDE="${MARKLINE_NODE_INCLUDE_DIR:-$(node -p "require('path').resolve(process.execPath, '../../include/node')")}"
test -f "$NODE_INCLUDE/node_api.h"
NAPI_FLAGS=(-std=c++14 -O2 -shared -fPIC -DMARKLINE_NODE_HOST_TEST=1)
if [[ "$(uname -s)" == Darwin ]]; then NAPI_FLAGS+=(-undefined dynamic_lookup); fi
export MARKLINE_TEST_NAPI="$ARTIFACTS_DIR/markline_napi.node"
"${CXX:-c++}" "${NAPI_FLAGS[@]}" -I "$NODE_INCLUDE" -I "$ROOT/src/adapter/common" \
    "$ROOT/src/adapter/harmonyos/src/main/cpp/MarklineNapi.cpp" \
    -L "$BUILD_DIR" -lmarkline_ffi "-Wl,-rpath,$BUILD_DIR" -o "$MARKLINE_TEST_NAPI" \
    2>&1 | tee "$ARTIFACTS_DIR/napi-build.log"
for name in native_bridge playback scheduled_stream relayout layout_style custom_container activation demo_fonts; do
    node "$ROOT/src/adapter/harmonyos/tests/${name}_test.cjs" \
        2>&1 | tee "$ARTIFACTS_DIR/harmony-$name.log"
done
