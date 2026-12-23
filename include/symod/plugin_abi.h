#pragma once

#include <stddef.h>
#include <stdint.h>
#include <symod/attribute_abi.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Stable version of the plugin descriptor ABI. */
enum { SYMOD_PLUGIN_ABI_VERSION = 1 };

typedef struct symod_plugin_version {
    uint32_t major;
    uint32_t minor;
    uint32_t patch;
} symod_plugin_version;


typedef struct symod_plugin_release_requirement {
    uint32_t flags;
    symod_plugin_version minimum;
    symod_plugin_version exact;
} symod_plugin_release_requirement;

enum {
    SYMOD_PLUGIN_RELEASE_REQUIREMENT_MINIMUM = 1u << 0,
    SYMOD_PLUGIN_RELEASE_REQUIREMENT_EXACT = 1u << 1,
    SYMOD_PLUGIN_RELEASE_REQUIREMENT_KNOWN_FLAGS =
        SYMOD_PLUGIN_RELEASE_REQUIREMENT_MINIMUM | SYMOD_PLUGIN_RELEASE_REQUIREMENT_EXACT
};

typedef int (*symod_plugin_start_fn)(void);
typedef int (*symod_plugin_stop_fn)(void);

typedef struct symod_plugin_dependency {
    const char* id;
    const symod_attribute_pack* requirements;
    symod_plugin_release_requirement release_requirement;
} symod_plugin_dependency;

/** Descriptor returned by the exported symod_plugin_entry function.
 * The descriptor and referenced data must remain valid while the plugin
 * library is loaded. Lifecycle callbacks return zero on success.
 */
typedef struct symod_plugin_descriptor {
    uint32_t abi_version;
    const char* id;
    const char* name;
    symod_plugin_start_fn start;
    symod_plugin_stop_fn stop;
    const symod_plugin_dependency* dependencies;
    size_t dependency_count;
    const symod_attribute_pack* attributes;
    symod_plugin_version release_version;
} symod_plugin_descriptor;

typedef const symod_plugin_descriptor* (*symod_plugin_entry_fn)(void);

#ifdef __cplusplus
}
#endif
