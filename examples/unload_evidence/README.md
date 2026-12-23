# Linux unload evidence

Run `./scripts/demo-unload-evidence.sh` on Linux with procfs mounted.

The probe reports its stop callback and ELF destructor through a pipe.
The host checks the dynamic loader's program headers with
`dl_iterate_phdr` and the kernel's `/proc/self/maps` entries using the
artifact's device and inode. It queries `mincore` on the former base page,
which may already belong to an unrelated mapping. The artifact identity in
`/proc/self/maps` and the loader check establish removal. A regression check
reserves the former address without replacing existing mappings where possible.
It checks both the ordinary file-backed path
and a sealed memfd snapshot. The sealed admission provider in this example
only captures the file identity and allows loading. It supplies no trust
verification.

Two managers first share the same file-backed DSO. Shutting down the first
manager releases one reference and leaves the image mapped. Shutting down
the last manager must produce the destructor event and remove the image
from both views. The example also exercises explicit `unload` on a loaded,
non-running plugin and shutdown of a sealed snapshot.

The test establishes removal of the process's virtual mappings for this
probe. Linux may retain file pages in its page cache. It does not establish
physical RAM erasure, kernel module unloading, or that every third-party
DSO can be unloaded. Additional loader references, TLS destructors,
`RTLD_NODELETE` or GNU unique symbols can keep an image resident.
