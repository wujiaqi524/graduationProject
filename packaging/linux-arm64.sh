#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
build=build/linux-arm64-release
mkdir -p out
stage=$(mktemp -d "$PWD/out/linux-arm64.XXXXXXXX")
root=$stage/palletizing-linux-arm64
mkdir -p "$root"/{bin,config,migrations,docs}
for app in palletizing_server palletizing_client; do
    exe=$build/bin/$app
    LC_ALL=C readelf -h "$exe" | grep -q 'Machine:.*AArch64'
    deps=$(ldd "$exe")
    if grep -q 'not found' <<< "$deps"; then echo "$deps"; exit 1; fi
    install -m755 "$exe" "$root/bin/"
done
cp config/examples/*.json "$root/config/"
cp migrations/server/*.sql "$root/migrations/"
cp docs/Linux-ARM64.md "$root/docs/"
cp scripts/initialize-admin.py "$root/"
printf '%s\n' '{"platform":"Linux","architecture":"ARM64","executables":["bin/palletizing_client","bin/palletizing_server"]}' > "$root/package-manifest.json"
tar -C "$stage" -czf "$stage/palletizing-linux-arm64.tar.gz" palletizing-linux-arm64
mv "$stage/palletizing-linux-arm64.tar.gz" out/
echo "Package: out/palletizing-linux-arm64.tar.gz"
