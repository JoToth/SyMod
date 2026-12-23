#include <symod/attribute.hpp>
#include <symod/plugin_abi.h>

namespace {
int start() noexcept { return 0; }
int stop() noexcept { return 0; }

constexpr symod::StaticAttributePack<1> requirements{
    {SYMOD_ATTRIBUTE_ABI_VERSION + 1u, sizeof(symod::StaticAttributePack<1>)},
    {{"symod.test.requirement", SYMOD_ATTRIBUTE_STRING, 0, {.string_value = "value"}}},
};
constexpr symod_plugin_dependency dependencies[]{{"symod.test.valid", &requirements.header}};
constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION, "symod.test.invalid-requirement-abi",
    "SyMod invalid requirement ABI test plugin", &start, &stop, dependencies, 1};
}
extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept { return &descriptor; }
