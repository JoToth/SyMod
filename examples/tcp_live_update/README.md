# TCP live update

Run `scripts/demo-tcp-live-update.sh` on Linux. It builds and starts a
server host and a client host on a loopback TCP port chosen by the OS.

The client sends BIMM and PING, waiting for BAMM and PONG. It then sends
UPDATE and waits for UPDATED. The server replaces its v1 plugin with v2
using stateful reload. The client also switches its local plugin to v2
and sends BIMM and PING again, receiving BAMMv2 and PONGv2. QUIT/BYE
ends the session normally.

Every response starts with the absolute request number on the connection,
for example `#1 BAMM`, `#3 UPDATED`, `#4 BAMMv2`. UPDATE and QUIT
also count as requests. The server host owns the counter, which continues
across plugin replacement. It starts at 1 for each new connection.

The hosts own their sockets. Neither plugin owns or closes the connection.
The server accepts exactly once and never reconnects. Newline-delimited
frames are assembled from the TCP byte stream, with bounded frame sizes
and partial send/receive handling. A separate test checks fragmented and
coalesced frames. The client and server are separate OS processes, each
hosting its own SyMod plugin. The service ABI is example-specific, and
the local plugins are unsigned. Workers isolation is disabled.

Set `SYMOD_DEMO_BUILD_DIR` and `SYMOD_VERIFY_JOBS` to customize the build.
