#pragma once

#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>

namespace symod {

class Plugin;
class PluginCallHandle;

class LoadError final : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class SharedLibrary final {
public:
    [[nodiscard]] static SharedLibrary load(const std::filesystem::path& path);

    SharedLibrary(SharedLibrary&& other) noexcept;
    SharedLibrary& operator=(SharedLibrary&& other) noexcept;
    SharedLibrary(const SharedLibrary&) = delete;
    SharedLibrary& operator=(const SharedLibrary&) = delete;
    ~SharedLibrary();

    [[nodiscard]] bool has_symbol(std::string_view name) const;

private:
    friend class Plugin;
    friend class PluginCallHandle;

    explicit SharedLibrary(void* handle) noexcept;
    [[nodiscard]] void* find_symbol(std::string_view name) const;
    void unload() noexcept;

    void* handle_{};
};

} // namespace symod
