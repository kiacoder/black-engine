#pragma once
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace black::platform {
// Owns a Vulkan loader reference. No driver or instance is created here.
class VulkanLoader {
public:
    VulkanLoader() = default;
    ~VulkanLoader() { Close(); }
    VulkanLoader(const VulkanLoader&) = delete;
    VulkanLoader& operator=(const VulkanLoader&) = delete;
    bool Open() noexcept {
        if (handle_) return true;
#ifdef _WIN32
        handle_ = LoadLibraryW(L"vulkan-1.dll");
#else
        handle_ = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
#endif
        return handle_ != nullptr;
    }
    void Close() noexcept {
        if (!handle_) return;
#ifdef _WIN32
        FreeLibrary(handle_);
#else
        dlclose(handle_);
#endif
        handle_ = nullptr;
    }
    template<class T> T Symbol(const char* name) const noexcept {
        if (!handle_ || !name) return nullptr;
#ifdef _WIN32
        return reinterpret_cast<T>(GetProcAddress(handle_, name));
#else
        return reinterpret_cast<T>(dlsym(handle_, name));
#endif
    }
private:
#ifdef _WIN32
    HMODULE handle_ = nullptr;
#else
    void* handle_ = nullptr;
#endif
};
}
