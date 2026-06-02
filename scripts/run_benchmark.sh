#!/bin/bash
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="$ROOT/build"
LOG="$ROOT/log.txt"
if [ ! -f "$BUILD_DIR/benchmark" ]; then
    echo "building..."
    cd "$BUILD_DIR"
    cmake -DBUILD_BENCHMARK=ON ..
    make -j$(nproc) benchmark
fi
CORES=$(nproc)
{
echo "============================================"
echo " process_pool benchmark report"
echo " machine: $(uname -m)  cores: $CORES"
echo " kernel: $(uname -r)"
echo " date: $(date '+%Y-%m-%d %H:%M:%S')"
echo "============================================"
echo ""
echo "--- 4 workers / 50000 tasks ---"
"$BUILD_DIR/benchmark" 4 50000
echo ""
echo "--- 8 workers / 100000 tasks ---"
"$BUILD_DIR/benchmark" 8 100000
echo ""
echo "--- 16 workers / 200000 tasks ---"
"$BUILD_DIR/benchmark" 16 200000
echo ""
echo "report saved to $LOG"
} | tee "$LOG"
