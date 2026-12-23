#!/bin/bash

#
#  ci_android_instrumentation.sh
#  Markline
#
#  Created by tsuijunxi on 11/11/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
#

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ARTIFACTS_ROOT="${MARKLINE_CI_ARTIFACTS_DIR:-$ROOT/artifacts/android/instrumentation}"
mkdir -p "$ARTIFACTS_ROOT"
ARTIFACTS_ROOT="$(cd "$ARTIFACTS_ROOT" && pwd)"
ARTIFACTS_DIR="$(mktemp -d "$ARTIFACTS_ROOT/run.XXXXXX")"
echo "Android instrumentation logs and reports: $ARTIFACTS_DIR"
collect_reports() {
    for module in "$ROOT/src/adapter/android/markline" "$ROOT/sample/android/app"; do
        local name="$(basename "$module")"
        local source="$module/build/outputs/androidTest-results"
        if [[ -d "$source" ]]; then cp -R "$source" "$ARTIFACTS_DIR/$name-results"; fi
    done
}
trap collect_reports EXIT
cd "$ROOT/sample/android"
./gradlew --no-daemon :markline:connectedDebugAndroidTest 2>&1 | tee "$ARTIFACTS_DIR/library.log"
# Keep this filter scoped to the sample task; the SDK has a separate test application.
./gradlew --no-daemon :app:connectedDebugAndroidTest \
    -Pandroid.testInstrumentationRunnerArguments.class=com.tsuijunxi.markline.MarklineImageLoaderIntegrationTest,com.tsuijunxi.markline.MarklineChatDemoTest,com.tsuijunxi.markline.MarklineRenderCorpusTest,com.tsuijunxi.markline.MarklineLongStreamLoopTest,com.tsuijunxi.markline.MarklineLargeMessageProfileTest \
    2>&1 | tee "$ARTIFACTS_DIR/sample.log"
