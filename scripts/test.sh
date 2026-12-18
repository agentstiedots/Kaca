#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
mkdir -p build
clang++ -std=c++17 -O2 -Wall -Wextra tests/core.cpp -o build/core
build/core
clang++ -std=c++17 -O2 -Wall -fobjc-arc tests/mac.mm -framework Cocoa -framework ScreenCaptureKit -framework Carbon -framework CoreGraphics -o build/mac-test
build/mac-test
clang++ -std=c++17 -O2 -Wall -fobjc-arc tests/permissions.mm -framework Cocoa -framework ScreenCaptureKit -framework Carbon -framework CoreGraphics -o build/permissions
build/permissions
