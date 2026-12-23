#pragma once

// Fixed-size records fit in a single atomic pipe write.
struct MassStartEvent {
    char id[62];
    unsigned char version;
    unsigned char success;
};
static_assert(sizeof(MassStartEvent) == 64);
