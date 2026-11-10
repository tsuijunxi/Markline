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
cd "$ROOT/sample/android"
./gradlew --no-daemon :markline:connectedDebugAndroidTest
./gradlew --no-daemon :app:connectedDebugAndroidTest -Pandroid.testInstrumentationRunnerArguments.class=com.tsuijunxi.markline.MarklineImageLoaderIntegrationTest
