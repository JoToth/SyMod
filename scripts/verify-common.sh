#!/usr/bin/env bash
# Shared configuration for the verification gates.
verify_workers="${SYMOD_VERIFY_WORKERS:-OFF}"
case "$verify_workers" in
  ON|OFF) ;;
  *) echo "SYMOD_VERIFY_WORKERS must be ON or OFF" >&2; exit 2 ;;
esac
verify_jobs="${SYMOD_VERIFY_JOBS:-$(nproc)}"
[[ "$verify_jobs" =~ ^[1-9][0-9]*$ ]] || { echo "Invalid SYMOD_VERIFY_JOBS" >&2; exit 2; }
verify_keep_builds="${SYMOD_VERIFY_KEEP_BUILDS:-OFF}"
case "$verify_keep_builds" in
  ON|OFF) ;;
  *) echo "SYMOD_VERIFY_KEEP_BUILDS must be ON or OFF" >&2; exit 2 ;;
esac
workers_cmake_args=("-DSYMOD_ENABLE_WORKERS_ISOLATION=$verify_workers")
