# Mass plugin update

Run `./scripts/demo-mass-live-update.sh` from the source root on Linux.

The example builds a finite four-level tree rooted at A. Each non-leaf
loads three children named A, B and C. Paths identify distinct instances,
so A/B/B/C is `mass.A.B.B.C`. The tree contains 1 + 3 + 9 + 27 = 40 plugins.

The first transaction migrates all nodes from v1 to v2, adding a sum to
each node's state. The second attempts v3. Only `mass.A.B.B.C` has a
failing v3 start callback. The subtree transaction restores the entire
tree to v2. The host checks every node's version, running state, parent,
preserved counters and sums, and successful processing after rollback.

The 120 module artifacts are built from the same source with distinct IDs
and versions. The demo uses ownership relationships established by
`load_child`. It performs one transaction rooted at `mass.A`.

## Evidence

The demo records actual v3 start callbacks through a pipe and checks the
failure ID and startup sequence. It compares each node's observed state
before and after rollback and checks a subsequent request. The summary
is printed only after these checks succeed.

Beside the generated `plugins-Debug.tsv` manifest, the demo writes
`plugins-Debug.tsv.evidence.tsv` and `plugins-Debug.tsv.starts.tsv`.
The first contains per-node observations and the second contains startup
events. The reports can be checked independently with

```sh
python3 examples/mass_live_update/verify_evidence.py \
  build-live-demo/examples/mass_live_update/plugins-Debug.tsv.evidence.tsv \
  build-live-demo/examples/mass_live_update/plugins-Debug.tsv.starts.tsv
```

These are observations from the demo process, not cryptographically
authenticated audit records.

The checked-in `evidence/sample-state.tsv` and `evidence/sample-starts.tsv`
are observations from a completed local run. The demo script requires
Python 3 to run the independent report checker. CTest also runs that
checker when Python 3 is available. The checker rejects altered state
and missing or reordered startup events.
