#!/bin/bash

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT/src/adapter/android"
./gradlew --no-daemon :markline:connectedDebugAndroidTest
./gradlew --no-daemon :app:connectedDebugAndroidTest -Pandroid.testInstrumentationRunnerArguments.class=com.tsuijunxi.markline.MarklineImageLoaderIntegrationTest
