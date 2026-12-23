#!/usr/bin/env bash
set -euo pipefail
server="${1:?server executable required}"
client="${2:?client executable required}"
server_v1="${3:?server v1 required}"
server_v2="${4:?server v2 required}"
client_v1="${5:?client v1 required}"
client_v2="${6:?client v2 required}"
work="$(mktemp -d "${TMPDIR:-/tmp}/symod-tcp-demo-XXXXXX")"
server_pid=
cleanup() {
  local status=$?
  if [[ -n "$server_pid" ]]; then kill "$server_pid" 2>/dev/null || true; wait "$server_pid" 2>/dev/null || true; fi
  if [[ $status != 0 ]]; then
    echo "TCP demo failed" >&2
    for log in "$work/server.log" "$work/client.log"; do [[ ! -f "$log" ]] || cat "$log" >&2; done
  fi
  rm -rf "$work"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
"$server" "$work/port" "$server_v1" "$server_v2" > "$work/server.log" 2>&1 &
server_pid=$!
for ((i=0; i<300; ++i)); do
  [[ ! -s "$work/port" ]] || break
  kill -0 "$server_pid" 2>/dev/null || { wait "$server_pid" || true; server_pid=; exit 1; }
  sleep 0.05
done
[[ -s "$work/port" ]] || { echo "Server startup timed out" >&2; exit 1; }
read -r port < "$work/port"
"$client" "$port" "$client_v1" "$client_v2" > "$work/client.log" 2>&1
wait "$server_pid"
server_pid=
cat "$work/server.log" "$work/client.log"
grep -Fx 'server accepted connection=1' "$work/server.log" >/dev/null
grep -Fx 'server PASS accepted=1' "$work/server.log" >/dev/null
grep -Fx 'client PASS connections=1' "$work/client.log" >/dev/null
grep -Fx 'client sent=BIMM received=#1 BAMM' "$work/client.log" >/dev/null
grep -Fx 'client sent=PING received=#2 PONG' "$work/client.log" >/dev/null
grep -Fx 'client sent=UPDATE received=#3 UPDATED' "$work/client.log" >/dev/null
grep -Fx 'client sent=BIMM received=#4 BAMMv2' "$work/client.log" >/dev/null
grep -Fx 'client sent=PING received=#5 PONGv2' "$work/client.log" >/dev/null
grep -Fx 'client sent=QUIT received=#6 BYE' "$work/client.log" >/dev/null
echo 'TCP live update PASS; one connection throughout'
