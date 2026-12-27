#!/usr/bin/env bash
set -euo pipefail
project_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
source "$project_dir/scripts/wsl-env.sh"
build_dir="${GRADUATION_BUILD_DIR:-$project_dir/build/wsl-debug}"
action="${1:-verify}"
configure() {
  cmake -S "$project_dir" -B "$build_dir" -G Ninja \
    -DCMAKE_BUILD_TYPE=Debug -DCMAKE_PREFIX_PATH="$GRADUATION_DEPS/usr" \
    -DQt6Charts_DIR="$GRADUATION_DEPS/usr/lib/x86_64-linux-gnu/cmake/Qt6Charts" "${@:1}"
}
case "$action" in
  configure) shift; configure "$@" ;;
  build) cmake --build "$build_dir" --parallel "${GRADUATION_JOBS:-2}" ;;
  test) ctest --test-dir "$build_dir" --output-on-failure ;;
  verify) configure; cmake --build "$build_dir" --parallel "${GRADUATION_JOBS:-2}"; ctest --test-dir "$build_dir" --output-on-failure ;;
  server) shift; cd "$project_dir"; exec "$build_dir/bin/palletizing_server" "$@" ;;
  client) shift; cd "$project_dir"; exec "$build_dir/bin/palletizing_client" "$@" ;;
  probe) shift; exec "$build_dir/bin/capabilities_probe" "$@" ;;
  scenario) shift; exec python3 "$project_dir/tools/scenario_runner/business_scenario.py" \
    --server "$build_dir/bin/palletizing_server" --probe "$build_dir/bin/production_rpc_probe" "$@" ;;
  stability) shift; exec python3 "$project_dir/tools/stability_experiment.py" \
    --server "$build_dir/bin/palletizing_server" --probe "$build_dir/bin/production_rpc_probe" \
    --evidence "$project_dir/evidence/stability" "$@" ;;
  *) echo "Usage: bash scripts/dev.sh {configure|build|test|verify|server|client|probe|scenario|stability} [arguments]" >&2; exit 2 ;;
esac
