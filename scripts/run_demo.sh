#!/bin/bash
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="$ROOT/build"
if [ ! -f "$BUILD_DIR/simple_demo" ]; then
    echo "building first..."
    bash "$ROOT/scripts/build.sh"
fi
echo "=== simple_demo ==="
"$BUILD_DIR/simple_demo"
echo "=== echo_server ==="
"$BUILD_DIR/echo_server"
echo "=== cpu_task_demo ==="
"$BUILD_DIR/cpu_task_demo"
echo "all demos done"
