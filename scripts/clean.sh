#!/bin/bash
set -e
BUILD_DIR="$(cd "$(dirname "$0")/.." && pwd)/build"
if [ -d "$BUILD_DIR" ]; then
    rm -rf "$BUILD_DIR"
    echo "build dir cleaned"
fi
