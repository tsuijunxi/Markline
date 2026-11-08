#!/bin/bash

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT/src/adapter/android"
./gradlew :markline:assembleDebug :app:assembleDebug :markline:marklinePublishDryRun
