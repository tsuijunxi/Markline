#!/bin/bash

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT/sample/ios"
pod install

xcodebuild -workspace Markline.xcworkspace -scheme Markline-Example -destination 'generic/platform=iOS Simulator' build CODE_SIGNING_ALLOWED=NO

DEVICE_ID="$(xcrun simctl list devices available -j | ruby -rjson -e 'devices = JSON.parse(STDIN.read).fetch("devices").values.flatten; device = devices.find { |item| item["isAvailable"] && item["name"].start_with?("iPhone") }; abort("No available iPhone simulator") unless device; puts device.fetch("udid")')"
xcodebuild -workspace Markline.xcworkspace -scheme Markline-Example -destination "platform=iOS Simulator,id=$DEVICE_ID" test CODE_SIGNING_ALLOWED=NO
