#!/bin/sh

set -eu

ROOT="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
ANDROID_ROOT="$ROOT/src/adapter/android"
cd "$ANDROID_ROOT"
exec "$ANDROID_ROOT/gradlew" "$@"
