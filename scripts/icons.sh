#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/Kaca.iconset
cp assets/Kaca.png build/icon.png >/dev/null
for size in 16 32 128 256 512; do
    base=build/Kaca.iconset/icon_${size}x${size}
    sips -z "$size" "$size" build/icon.png --out "$base.png" >/dev/null
    sips -z "$((size*2))" "$((size*2))" build/icon.png --out "$base@2x.png" >/dev/null
done
iconutil -c icns build/Kaca.iconset -o assets/Kaca.icns
ruby -e '
icons = [16,32,64,128,256].map do |n|
  path = n==64 ? "32x32@2x" : "#{n}x#{n}"
  [n%256,File.binread("build/Kaca.iconset/icon_#{path}.png")]
end
offset=6+16*icons.size
header=[0,1,icons.size].pack("v3")
icons.each do |n,png|
  header << [n,n,0,0,1,32,png.size,offset].pack("C4v2V2")
  offset+=png.size
end
File.binwrite("assets/Kaca.ico",header+icons.map(&:last).join)'
