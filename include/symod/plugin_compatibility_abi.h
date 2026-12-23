#pragma once

#include <stdint.h>
#include <symod/plugin_abi.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { SYMOD_PLUGIN_COMPATIBILITY_ABI_VERSION = 1 };

typedef int (*symod_plugin_can_transition_fn)(symod_plugin_version from_version,
                                               symod_plugin_version to_version);

typedef struct symod_plugin_compatibility_api {
    uint32_t abi_version;
    symod_plugin_can_transition_fn can_transition;
} symod_plugin_compatibility_api;

typedef const symod_plugin_compatibility_api* (*symod_plugin_compatibility_entry_fn)(void);

#ifdef __cplusplus
}
#endif
