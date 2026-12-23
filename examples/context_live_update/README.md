# Context evolution

The host loads a stateful service and processes four inputs. Schema 1 stores
a count. Schema 2 adds a sum initialized to zero. Schema 3 adds a maximum,
but its startup deliberately fails. The manager restores v2 and its state.
The final downgrade to v1 preserves the count and discards the sum.

The host supplies explicit schema converters to the compatibility-aware
stateful reload API. The example uses fixed-width little-endian fields.
Run `scripts/demo-context-live-update.sh` on Linux.
