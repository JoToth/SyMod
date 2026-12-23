#include <symod/shared_library.hpp>

#include <dlfcn.h>

#include <string>
#include <utility>

namespace symod {

SharedLibrary::SharedLibrary(void* handle) noexcept : handle_{handle} {}

SharedLibrary SharedLibrary::load(const std::filesystem::path& path) {
    void* handle = ::dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (handle == nullptr) {
        const char* error = ::dlerror();
        throw LoadError{error != nullptr ? error : "dlopen failed"};
    }
    return SharedLibrary{handle};
}

SharedLibrary::SharedLibrary(SharedLibrary&& other) noexcept
    : handle_{std::exchange(other.handle_, nullptr)} {}

SharedLibrary& SharedLibrary::operator=(SharedLibrary&& other) noexcept {
    if (this != &other) {
        if (handle_ != nullptr) {
            ::dlclose(handle_);
        }
        handle_ = std::exchange(other.handle_, nullptr);
    }
    return *this;
}

SharedLibrary::~SharedLibrary() {
    unload();
}

void SharedLibrary::unload() noexcept {
    if (handle_ != nullptr) {
        ::dlclose(std::exchange(handle_, nullptr));
    }
}

void* SharedLibrary::find_symbol(std::string_view name) const {
    const std::string null_terminated_name{name};
    ::dlerror();
    void* symbol = ::dlsym(handle_, null_terminated_name.c_str());
    const char* error = ::dlerror();
    return error == nullptr ? symbol : nullptr;
}

bool SharedLibrary::has_symbol(std::string_view name) const {
    return find_symbol(name) != nullptr;
}

} // namespace symod
