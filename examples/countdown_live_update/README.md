# Countdown live update

Run `scripts/demo-countdown.sh` from the repository root on Linux.

The counter starts at zero and prints one step per second. After a randomly
selected 5–10 ticks, v2 takes over with increment +2. Three ticks later
v3 fails to start and SyMod restores v2. After another three ticks, v4
takes over with increment -1 and stops at zero. Each step checks the
counter against the previous value, including across reloads.

For a faster, reproducible run, use
`scripts/demo-countdown.sh --tick-ms 20 --seed 42`.
The plugin service ABI is example-specific. Plugins are local and unsigned,
and Workers isolation is disabled. See the other examples for trust admission.

The executable also accepts four plugin paths followed by optional numeric
tick milliseconds and seed arguments.
