#!/usr/bin/env bash
set -euo pipefail
# The subtree scenario includes a failed rollback, failed retry and successful recovery.
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
exec "$root/scripts/demo-subtree-live-update.sh" "$@"
