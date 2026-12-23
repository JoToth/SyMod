#include <symod/attribute_abi.h>
#include <symod/plugin_abi.h>

namespace {
int start() noexcept { return 0; }
int stop() noexcept { return 0; }

constexpr symod_attribute_pack requirements{
    SYMOD_ATTRIBUTE_ABI_VERSION,
    static_cast<uint32_t>(sizeof(symod_attribute_pack) + 1u),
};
constexpr symod_plugin_dependency dependencies[]{{"symod.test.valid", &requirements}};
constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION, "symod.test.invalid-requirement-size",
    "SyMod invalid requirement size test plugin", &start, &stop, dependencies, 1};
}
extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept { return &descriptor; }
