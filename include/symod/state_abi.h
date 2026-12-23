#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { SYMOD_PLUGIN_STATE_ABI_VERSION = 1 };

typedef size_t (*symod_plugin_state_size_fn)(void);
typedef int (*symod_plugin_state_export_fn)(
    void* destination,
    size_t destination_size,
    size_t* bytes_written,
    uint32_t* state_version);
typedef int (*symod_plugin_state_import_fn)(const void* source, size_t source_size, uint32_t state_version);

typedef struct symod_plugin_state_api {
    uint32_t abi_version;
    uint32_t state_version;
    symod_plugin_state_size_fn state_size;
    symod_plugin_state_export_fn export_state;
    symod_plugin_state_import_fn import_state;
} symod_plugin_state_api;

typedef const symod_plugin_state_api* (*symod_plugin_state_entry_fn)(void);

#ifdef __cplusplus
}
#endif
