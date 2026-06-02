#!/bin/bash
set -e
BUILD_DIR="$(cd "$(dirname "$0")/.." && pwd)/build"
mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"
cmake -DCMAKE_BUILD_TYPE=Release ..
make -j$(nproc)
echo "build done"
