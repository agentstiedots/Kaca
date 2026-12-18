#!/bin/bash
# A private per-user identity for local builds. Never install it as a trusted root.
set -euo pipefail
signer=${RCODESIGN:-build/rcodesign}
if [[ ! -x "$signer" ]]; then
    echo '请将 rcodesign 放在 build/rcodesign，或指定 RCODESIGN 路径。' >&2
    exit 1
fi
dir="$HOME/Library/Application Support/KachaBuild/signing"
key="$dir/local-key.pem"
cert="$dir/local-cert.pem"
if [[ ! -d "$dir" ]]; then
    (
        umask 077
        mkdir -p "$dir"
        /usr/bin/openssl req -new -x509 -newkey rsa:2048 -nodes -sha256 -days 3650 \
            -config scripts/local-signing.cnf -keyout "$key" -out "$cert"
        /usr/bin/openssl pkcs8 -topk8 -nocrypt -in "$key" -out "$dir/key.pk8"
        mv "$dir/key.pk8" "$key"
    )
fi
if [[ ! -s "$key" || ! -s "$cert" ]]; then
    echo '本机签名文件不完整。请恢复原文件以保持签名身份。' >&2
    exit 1
fi
"$signer" sign --pem-file "$cert" --pem-file "$key" --timestamp-url none "$1"
