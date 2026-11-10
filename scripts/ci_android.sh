#!/bin/bash

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT/sample/android"
./gradlew :markline:assembleDebug :app:verifySampleApk :markline:marklinePublishDryRun
