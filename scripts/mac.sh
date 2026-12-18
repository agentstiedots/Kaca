#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
app=dist/Kaca.app
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources" build
cp assets/Info.plist "$app/Contents/"
cp assets/Kaca.icns "$app/Contents/Resources/"
clang++ -std=c++17 -fobjc-arc -O2 -flto -Wl,-dead_strip -Wall -Wextra -arch arm64 -arch x86_64 -mmacosx-version-min=14.0 src/Mac.mm \
    -framework Cocoa -framework ScreenCaptureKit -framework Carbon -framework CoreGraphics -o build/Kaca
strip -x build/Kaca
cp build/Kaca "$app/Contents/MacOS/"
if [[ -n "${KACA_SIGN_IDENTITY:-}" ]]; then
    codesign --force --sign "$KACA_SIGN_IDENTITY" "$app"
else
    bash scripts/sign-local.sh "$app"
fi
codesign --verify --strict --deep "$app"
ditto -c -k --keepParent --norsrc "$app" dist/Kaca-1.4.2-macOS.zip
