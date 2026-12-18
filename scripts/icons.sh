#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
# Only needed when updating the SVG. See assets/icon-prompt.md.
mkdir -p build
icons=$(mktemp -d "$PWD/build/icons.XXXXXX")
trap 'rm -rf "$icons"' EXIT
setdir="$icons/Kaca.iconset"
mkdir "$setdir"
NODE_PATH="$PWD/build/icon-tools/node_modules" node - "$setdir" <<'JS'
const fs = require('node:fs')
const { Resvg } = require('@resvg/resvg-js')
const svg = fs.readFileSync('assets/Kaca.svg')
const sizes = [16, 32, 64, 128, 256]
const header = Buffer.alloc(6 + 16 * sizes.length)
header.writeUInt16LE(1, 2)
header.writeUInt16LE(sizes.length, 4)
const layers = [header]
let offset = header.length
for (const size of [...sizes, 512]) {
    const png = new Resvg(svg, {
        fitTo: { mode: 'width', value: size },
        font: { loadSystemFonts: false }
    }).render().asPng()
    const name = size === 64 ? '32x32@2x' : `${size}x${size}`
    fs.writeFileSync(`${process.argv[2]}/icon_${name}.png`, png)
    if (size === 512) break

    // ICO stores 256 as zero. Each directory entry points to a complete PNG.
    const entry = 6 + 16 * (layers.length - 1)
    header[entry] = header[entry + 1] = size % 256
    header.writeUInt16LE(1, entry + 4)
    header.writeUInt16LE(32, entry + 6)
    header.writeUInt32LE(png.length, entry + 8)
    header.writeUInt32LE(offset, entry + 12)
    layers.push(png)
    offset += png.length
}
fs.writeFileSync('assets/Kaca.ico', Buffer.concat(layers))
JS
iconutil -c icns "$setdir" -o assets/Kaca.icns
cp "$setdir/icon_256x256.png" assets/Kaca.png
