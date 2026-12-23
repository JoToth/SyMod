#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="${SYMOD_DEMO_BUILD_DIR:-$root/build-live-demo}"
jobs="${SYMOD_VERIFY_JOBS:-$(nproc)}"
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Debug \
  -DSYMOD_BUILD_TESTS=OFF -DSYMOD_BUILD_EXAMPLES=ON -DSYMOD_ENABLE_WORKERS_ISOLATION=OFF
cmake --build "$build" --parallel "$jobs" --target symod_tcp_server symod_tcp_client \
  symod_tcp_server_v1 symod_tcp_server_v2 symod_tcp_client_v1 symod_tcp_client_v2
demo="$build/examples/tcp_live_update"
exec bash "$root/examples/tcp_live_update/run.sh" "$demo/symod_tcp_server" "$demo/symod_tcp_client" \
  "$demo/symod_tcp_server_v1.so" "$demo/symod_tcp_server_v2.so" \
  "$demo/symod_tcp_client_v1.so" "$demo/symod_tcp_client_v2.so"
