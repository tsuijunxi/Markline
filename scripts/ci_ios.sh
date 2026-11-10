#!/bin/bash

#
#  ci_ios.sh
#  Markline
#
#  Created by tsuijunxi on 11/11/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
#

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ARTIFACTS_ROOT="${MARKLINE_CI_ARTIFACTS_DIR:-$ROOT/artifacts/ios}"
mkdir -p "$ARTIFACTS_ROOT"
ARTIFACTS_ROOT="$(cd "$ARTIFACTS_ROOT" && pwd)"
ARTIFACTS_DIR="$(mktemp -d "$ARTIFACTS_ROOT/run.XXXXXX")"
echo "iOS logs and test results: $ARTIFACTS_DIR"
xcodebuild -version | tee "$ARTIFACTS_DIR/environment.log"
xcrun simctl list devices available -j > "$ARTIFACTS_DIR/simulators.json"

cd "$ROOT/sample/ios"
pod install 2>&1 | tee "$ARTIFACTS_DIR/pod-install.log"

xcodebuild -workspace Markline.xcworkspace -scheme Markline-Example -destination 'generic/platform=iOS Simulator' build CODE_SIGNING_ALLOWED=NO 2>&1 | tee "$ARTIFACTS_DIR/build.log"

DEVICE_ID="$(ruby -rjson -e 'devices = JSON.parse(File.read(ARGV.fetch(0))).fetch("devices").values.flatten; device = devices.find { |item| item["isAvailable"] && item["name"].start_with?("iPhone") }; abort("No available iPhone simulator") unless device; puts device.fetch("udid")' "$ARTIFACTS_DIR/simulators.json")"
echo "Test simulator: $DEVICE_ID" | tee -a "$ARTIFACTS_DIR/environment.log"
RESULT_BUNDLE="$ARTIFACTS_DIR/TestResults.xcresult"
if xcodebuild -workspace Markline.xcworkspace -scheme Markline-Example -destination "platform=iOS Simulator,id=$DEVICE_ID" -resultBundlePath "$RESULT_BUNDLE" test CODE_SIGNING_ALLOWED=NO 2>&1 | tee "$ARTIFACTS_DIR/test.log"; then
    exit 0
else
    TEST_STATUS=$?
fi

if xcrun xcresulttool get test-results summary --path "$RESULT_BUNDLE" > "$ARTIFACTS_DIR/test-summary.json" 2> "$ARTIFACTS_DIR/test-summary-error.log"; then
    ruby -rjson - "$ARTIFACTS_DIR/test-summary.json" <<'RUBY' || true
summary = JSON.parse(File.read(ARGV.fetch(0)))
failures = summary.fetch("testFailures", [])
puts "\n=== XCTest failure details (#{failures.size} issues) ==="
failures.first(100).each do |failure|
  puts "\n#{failure.fetch('testName')} [#{failure.fetch('targetName')}]"
  puts failure.fetch("failureText")
end
puts "Remaining issues are in the uploaded test report." if failures.size > 100
RUBY
else
    echo "Could not extract XCTest failure details; see the uploaded logs and result bundle."
fi

exit "$TEST_STATUS"
