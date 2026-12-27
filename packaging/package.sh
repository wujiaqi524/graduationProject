#!/usr/bin/env bash
set -euo pipefail
project_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
build_dir="${1:-$project_dir/build/wsl-debug}"
out_dir="${2:-$project_dir/dist/palletizing-monitor}"
rm -rf "$out_dir"
mkdir -p "$out_dir/bin" "$out_dir/config" "$out_dir/migrations" "$out_dir/docs"
for executable in palletizing_client palletizing_server; do
  test -x "$build_dir/bin/$executable"
  cp "$build_dir/bin/$executable" "$out_dir/bin/"
done
cp -R "$project_dir/config/examples" "$out_dir/config/"
cp -R "$project_dir/migrations/server" "$out_dir/migrations/"
cp "$project_dir/README.md" "$project_dir/docs/S27-S30剩余实施计划.md" "$out_dir/docs/"
cat > "$out_dir/README.txt" <<'TXT'
Palletizing Monitor release layout

bin/             Client and server executables
config/examples/ Example configurations without credentials
migrations/      Server migration resources
docs/             Build and operation notes

Initialize an administrator before the first server start. Runtime databases,
keys, logs, and tokens must be created outside this release directory.
TXT
printf 'PACKAGE_OK %s\n' "$out_dir"
