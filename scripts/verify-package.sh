#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
source "$root/scripts/verify-common.sh"
dependency_prefixes="${CMAKE_PREFIX_PATH:-}"
dependency_prefixes="${dependency_prefixes//:/;}"
build_root="${SYMOD_VERIFY_BUILD_ROOT:-$root}/build-package"
provider_build="$build_root/provider"
prefix="$build_root/prefix"
consumer_source="$root/tests/packaging/consumer"
generic_build="$build_root/consumer-generic"
exact_build="$build_root/consumer-exact"

rm -rf "$build_root"

cmake -S "$root" -B "$provider_build" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$prefix" \
  -DSYMOD_BUILD_TESTS=OFF \
  -DSYMOD_BUILD_EXAMPLES=OFF \
  "${workers_cmake_args[@]}"
cmake --build "$provider_build" --parallel "$verify_jobs"
cmake --install "$provider_build"

if [[ "$verify_workers" == ON ]]; then
  workers_prefix_file="$provider_build/symod-workers-prefix.txt"
  [[ -s "$workers_prefix_file" ]] || { echo "Workers dependency prefix missing" >&2; exit 1; }
  dependency_prefixes="${dependency_prefixes};$(cat "$workers_prefix_file")"
fi

probe_source="$root/tests/packaging/private-access-probe/probe.cpp"
probe_object="$build_root/private-access-probe.o"
if c++ -std=c++20 -I"$prefix/include" -c "$probe_source" -o "$probe_object" >/dev/null 2>&1; then
  echo "SyMod package acceptance FAIL: installed SDK exposes PluginManager test-only private access seam" >&2
  exit 1
fi

if find "$prefix/include/symod/detail" -type f -print -quit 2>/dev/null | grep -q .; then
  echo "SyMod package acceptance FAIL: internal symod/detail headers are installed as public SDK surface" >&2
  find "$prefix/include/symod/detail" -type f -print >&2
  exit 1
fi

project_version="$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' "$provider_build/CMakeCache.txt")"
if [[ -z "$project_version" ]]; then
  echo "unable to determine configured SyMod project version" >&2
  exit 1
fi

cmake -S "$consumer_source" -B "$generic_build" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="$prefix;$dependency_prefixes"
cmake --build "$generic_build" --parallel "$verify_jobs"
"$generic_build/symod_downstream_consumer"
if [[ -x "$generic_build/symod_downstream_trust_consumer" ]]; then
  "$generic_build/symod_downstream_trust_consumer"
else
  echo "SyMod package acceptance FAIL: installed package does not expose SyMod::openssl_trust_backend" >&2
  exit 1
fi

cmake -S "$consumer_source" -B "$exact_build" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="$prefix;$dependency_prefixes" \
  -DSYMOD_REQUIRED_VERSION="$project_version" \
  -DSYMOD_REQUIRE_EXACT_VERSION=ON
cmake --build "$exact_build" --parallel "$verify_jobs"
"$exact_build/symod_downstream_consumer"
"$exact_build/symod_downstream_trust_consumer"

# A full installation must also support core consumers without optional SDKs.
for core_mode in explicit default; do
  core_consumer_build="$build_root/consumer-core-$core_mode"
  explicit_core=ON
  [[ "$core_mode" == explicit ]] || explicit_core=OFF
  cmake -S "$root/tests/packaging/core-consumer" -B "$core_consumer_build" \
    -DCMAKE_PREFIX_PATH="$prefix;$dependency_prefixes" \
    -DCMAKE_DISABLE_FIND_PACKAGE_OpenSSL=TRUE \
    -DCMAKE_DISABLE_FIND_PACKAGE_Workers=TRUE \
    -DSYMOD_EXPLICIT_CORE="$explicit_core"
  cmake --build "$core_consumer_build" --parallel "$verify_jobs"
  "$core_consumer_build/core_consumer"
done
for component in openssl_trust_backend workers_isolation; do
  if cmake -S "$root/tests/packaging/core-consumer" -B "$build_root/consumer-missing-$component" \
    -DCMAKE_PREFIX_PATH="$prefix;$dependency_prefixes" \
    -DCMAKE_DISABLE_FIND_PACKAGE_OpenSSL=TRUE \
    -DCMAKE_DISABLE_FIND_PACKAGE_Workers=TRUE \
    -DSYMOD_REQUEST_UNAVAILABLE_COMPONENT="$component"; then
    echo "SyMod package acceptance FAIL: required missing component $component was accepted" >&2
    exit 1
  fi
done

core_only_root="$build_root/core-only"
core_only_provider="$core_only_root/provider"
core_only_prefix="$core_only_root/prefix"
core_only_consumer="$core_only_root/consumer"

cmake -S "$root" -B "$core_only_provider" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$core_only_prefix" \
  -DSYMOD_BUILD_TESTS=OFF \
  -DSYMOD_BUILD_EXAMPLES=OFF \
  -DSYMOD_BUILD_OPENSSL_TRUST_BACKEND=OFF \
  -DSYMOD_ENABLE_WORKERS_ISOLATION=OFF
cmake --build "$core_only_provider" --parallel "$verify_jobs"
cmake --install "$core_only_provider"

if [[ -e "$core_only_prefix/include/symod/openssl_trust_backend.hpp" ]]; then
  echo "SyMod package acceptance FAIL: OpenSSL backend header installed while component is disabled" >&2
  exit 1
fi

core_only_targets_file="$(find "$core_only_prefix" -path '*/cmake/SyMod/SyModTargets.cmake' -print -quit)"
if [[ -z "$core_only_targets_file" ]]; then
  echo "SyMod package acceptance FAIL: core-only package did not install SyModTargets.cmake" >&2
  exit 1
fi
if find "$core_only_prefix" -name 'SyModOpenSSLTargets.cmake' -print -quit | grep -q .; then
  echo "SyMod package acceptance FAIL: OpenSSL backend target exported while component is disabled" >&2
  exit 1
fi

cmake -S "$consumer_source" -B "$core_only_consumer" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="$core_only_prefix;$dependency_prefixes"
cmake --build "$core_only_consumer" --parallel "$verify_jobs"
"$core_only_consumer/symod_downstream_consumer"
if [[ -e "$core_only_consumer/symod_downstream_trust_consumer" ]]; then
  echo "SyMod package acceptance FAIL: downstream trust consumer exists for core-only package" >&2
  exit 1
fi

if [[ "$verify_workers" == ON ]]; then
  workers_consumer="$build_root/consumer-workers"
  cmake -S "$root/tests/packaging/workers-consumer" -B "$workers_consumer" \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$prefix;$dependency_prefixes"
  cmake --build "$workers_consumer" --parallel "$verify_jobs"
  verifier="$(find "$prefix" -type f -path '*/symod/symod_trust_verifier' -print -quit)"
  [[ -n "$verifier" && -x "$verifier" ]] || { echo "Installed verifier missing" >&2; exit 1; }
  "$workers_consumer/symod_workers_consumer" "$verifier"
  echo "SyMod Workers installed-package contract PASSED."
fi

echo "SyMod package acceptance PASS: core + optional OpenSSL trust backend ON/OFF + exact ${project_version} identity"
