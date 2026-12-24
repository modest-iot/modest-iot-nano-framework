#!/usr/bin/env bash

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
COMPONENT_DIR="$REPO_ROOT/platform/idf/components/modest_iot"
CONSUMER_SOURCE_DIR="$SCRIPT_DIR/package-consumer"
BUILD_ROOT="$REPO_ROOT/platform/idf/build/package-consumption"

for tool in compote idf.py tar; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        printf 'Required tool not found: %s. Activate the ESP-IDF environment first.\n' "$tool" >&2
        exit 1
    fi
done

if [[ -z "${IDF_PATH:-}" ]]; then
    printf 'IDF_PATH is not set. Activate the ESP-IDF environment first.\n' >&2
    exit 1
fi

mkdir -p "$BUILD_ROOT"
RUN_DIR="$(mktemp -d "$BUILD_ROOT/run.XXXXXX")"
trap 'rm -rf "$RUN_DIR"' EXIT

DIST_DIR="$RUN_DIR/dist"
PACKAGE_DIR="$RUN_DIR/modest_iot"
CONSUMER_DIR="$RUN_DIR/consumer"
mkdir -p "$DIST_DIR" "$PACKAGE_DIR" "$CONSUMER_DIR"
cp -R "$CONSUMER_SOURCE_DIR/." "$CONSUMER_DIR/"

compote component pack \
    --project-dir "$COMPONENT_DIR" \
    --name modest_iot \
    --version 0.1.0 \
    --dest-dir "$DIST_DIR"

shopt -s nullglob
ARCHIVES=("$DIST_DIR"/*.tgz)
if [[ "${#ARCHIVES[@]}" -ne 1 ]]; then
    printf 'Expected one component archive in %s, found %s.\n' "$DIST_DIR" "${#ARCHIVES[@]}" >&2
    exit 1
fi

tar -xzf "${ARCHIVES[0]}" -C "$PACKAGE_DIR"
if [[ ! -f "$PACKAGE_DIR/CMakeLists.txt" ]]; then
    printf 'Packed component archive does not contain CMakeLists.txt at its root.\n' >&2
    exit 1
fi

for package_file in LICENSE.md NOTICE; do
    if [[ ! -f "$PACKAGE_DIR/$package_file" ]]; then
        printf 'Packed component archive is missing %s.\n' "$package_file" >&2
        exit 1
    fi
done

export MODEST_IOT_PACKAGE_DIR="$PACKAGE_DIR"
export SDKCONFIG="$RUN_DIR/sdkconfig"

idf.py -C "$CONSUMER_DIR" -B "$RUN_DIR/build" set-target esp32
idf.py -C "$CONSUMER_DIR" -B "$RUN_DIR/build" build

ARCHIVE_NAME="${ARCHIVES[0]##*/}"
printf 'Package-consumption test passed for %s.\n' "$ARCHIVE_NAME"
