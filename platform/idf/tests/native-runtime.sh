#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TEST_DIR="$SCRIPT_DIR/native-runtime"
COMPONENT_DIR="$SCRIPT_DIR/../components/modest_iot"
CXX="${CXX:-g++}"
BUILD_DIR="$(mktemp -d "${TMPDIR:-/tmp}/modest_iot_native_runtime.XXXXXX")"

cleanup() {
    rm -rf "$BUILD_DIR"
}
trap cleanup EXIT

"$CXX" \
    -std=c++17 \
    -Wall -Wextra -Werror \
    -pthread \
    -fsanitize=address,undefined \
    -I"$TEST_DIR/fakes" \
    -I"$COMPONENT_DIR/include" \
    "$TEST_DIR/fakes/FakePlatform.cpp" \
    "$COMPONENT_DIR/src/Device.cpp" \
    "$COMPONENT_DIR/src/Led.cpp" \
    "$TEST_DIR/test.cpp" \
    -o "$BUILD_DIR/native-runtime-tests"

"$BUILD_DIR/native-runtime-tests"