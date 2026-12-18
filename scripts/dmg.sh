#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
app=dist/Kaca.app
version=$(plutil -extract CFBundleShortVersionString raw "$app/Contents/Info.plist")
codesign --verify --strict --deep "$app"
mkdir -p build
stage=$(mktemp -d "$PWD/build/dmg.XXXXXX")
trap 'rm -rf "$stage"' EXIT
ditto --norsrc --noextattr "$app" "$stage/Kaca.app"
ln -s /Applications "$stage/Applications"
cp LICENSE "$stage/LICENSE.txt"
output="dist/Kaca-$version-macOS-universal.dmg"
hdiutil create -ov -fs HFS+ -format ULMO -volname "Kaca $version" -srcfolder "$stage" "$output"
hdiutil verify "$output"
