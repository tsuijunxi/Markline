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
cd "$ROOT/sample/android"
./gradlew :markline:assembleDebug :app:verifySampleApk :markline:marklinePublishDryRun
