#!/bin/bash

#
#  ci_android.sh
#  Markline
#
#  Created by tsuijunxi on 11/11/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
#

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ARTIFACTS_ROOT="${MARKLINE_CI_ARTIFACTS_DIR:-$ROOT/artifacts/android/build}"
mkdir -p "$ARTIFACTS_ROOT"
ARTIFACTS_ROOT="$(cd "$ARTIFACTS_ROOT" && pwd)"
ARTIFACTS_DIR="$(mktemp -d "$ARTIFACTS_ROOT/run.XXXXXX")"
echo "Android build logs and reports: $ARTIFACTS_DIR"
collect_reports() {
    for variant in Debug Release; do
        local source="$ROOT/src/adapter/android/markline/build/test-results/test${variant}UnitTest"
        if [[ -d "$source" ]]; then cp -R "$source" "$ARTIFACTS_DIR/"; fi
    done
}
trap collect_reports EXIT
cd "$ROOT/sample/android"
./gradlew :markline:testDebugUnitTest :markline:testReleaseUnitTest \
    :markline:assembleDebug :app:verifySampleApk :app:assembleRelease \
    :markline:marklinePublishDryRun 2>&1 | tee "$ARTIFACTS_DIR/build.log"
python3 "$ROOT/scripts/check_android_debug_isolation.py" \
    --output "$ARTIFACTS_DIR/debug-isolation.json" 2>&1 | tee "$ARTIFACTS_DIR/debug-isolation.log"
