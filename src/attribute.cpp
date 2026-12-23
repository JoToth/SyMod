#include <symod/attribute.hpp>

namespace symod {

bool validate_attribute_pack(const symod_attribute_pack& pack) noexcept {
    if (pack.abi_version != SYMOD_ATTRIBUTE_ABI_VERSION) {
        return false;
    }

    if (pack.byte_size < sizeof(symod_attribute_pack)) {
        return false;
    }

    const auto payload_size =
        static_cast<std::size_t>(pack.byte_size) - sizeof(symod_attribute_pack);

    return payload_size % sizeof(symod_attribute) == 0;
}

std::size_t attribute_count(const symod_attribute_pack& pack) noexcept {
    if (!validate_attribute_pack(pack)) {
        return 0;
    }

    const auto payload_size =
        static_cast<std::size_t>(pack.byte_size) - sizeof(symod_attribute_pack);
    return payload_size / sizeof(symod_attribute);
}

} // namespace symod
