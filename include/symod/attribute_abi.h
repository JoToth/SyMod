#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { SYMOD_ATTRIBUTE_ABI_VERSION = 1 };

typedef enum symod_attribute_type {
    SYMOD_ATTRIBUTE_STRING = 1,
    SYMOD_ATTRIBUTE_UINT64 = 2,
    SYMOD_ATTRIBUTE_INT64 = 3,
    SYMOD_ATTRIBUTE_BOOL = 4
} symod_attribute_type;

typedef union symod_attribute_value {
    const char* string_value;
    uint64_t uint64_value;
    int64_t int64_value;
    uint8_t bool_value;
} symod_attribute_value;

typedef struct symod_attribute {
    const char* key;
    uint32_t type;
    uint32_t reserved;
    symod_attribute_value value;
} symod_attribute;

typedef struct symod_attribute_pack {
    uint32_t abi_version;
    uint32_t byte_size;
} symod_attribute_pack;

#ifdef __cplusplus
}
#endif
