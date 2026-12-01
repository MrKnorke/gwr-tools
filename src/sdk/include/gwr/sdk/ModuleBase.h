#pragma once

#include <gwr/Json.h>
#include <gwr/sdk/Module.h>

#include <imgui.h>

#include <format>
#include <string>

namespace gwr::sdk {

// One per binary: the core sets it for built-in modules, GWR_EXPORT_PLUGIN for plugins.
inline const HostApi* g_host = nullptr;

inline const HostApi& Host()
{
    return *g_host;
}

template <class... Args>
void Log(LogLevel level, const char* module_id, std::format_string<Args...> fmt, Args&&... args)
{
    if (g_host) g_host->log(level, module_id, std::format(fmt, std::forward<Args>(args)...).c_str());
}

inline void Toast(LogLevel level, const std::string& text)
{
    if (g_host) g_host->toast(level, text.c_str());
}

inline bool GameplayAllowed()
{
    return g_host && g_host->gameplay_allowed();
}

inline float Scale()
{
    return g_host ? g_host->ui_scale() : 1.0f;
}

// Default no-op implementation plus JSON settings through a reflected struct.
//   struct MySettings { int size = 3; };
//   class My final : public ModuleBase<MySettings> { ... };
template <class Settings>
class ModuleBase : public IModule {
public:
    explicit ModuleBase(const char* id) : id_(id) {}
    virtual ~ModuleBase() = default;

    void __cdecl Destroy() override { delete this; }
    void __cdecl Initialize() override {}
    void __cdecl Terminate() override {}
    void __cdecl Update(float) override {}
    void __cdecl Draw(bool*) override {}
    void __cdecl DrawSettings() override {}
    bool __cdecl WndProc(uint32_t, uintptr_t, intptr_t) override { return false; }

    void __cdecl LoadSettings(const char* data, size_t size) override
    {
        Settings loaded{};
        std::string error;
        if (size > 0 && json::FromString(std::string_view(data, size), loaded, &error)) settings_ = std::move(loaded);
        else if (size > 0) Log(LogLevel::Warn, id_, "settings ignored: {}", error);
        OnSettingsLoaded();
    }

    void __cdecl SaveSettings(SettingsWriter write, void* context) override
    {
        const auto text = json::ToString(settings_);
        write(context, text.data(), text.size());
    }

protected:
    virtual void OnSettingsLoaded() {}
    void RequestSave() const
    {
        if (g_host) g_host->request_save(id_);
    }

    const char* id_;
    Settings settings_{};
};

}

// Defines the two exports every plugin DLL needs and wires up the shared ImGui context.
#define GWR_EXPORT_PLUGIN(ModuleClass)                                                                        \
    extern "C" __declspec(dllexport) uint32_t __cdecl GwrPluginAbi() { return ::gwr::sdk::kAbiVersion; }     \
    extern "C" __declspec(dllexport) ::gwr::sdk::IModule* __cdecl GwrCreateModule(const ::gwr::sdk::HostApi* host) \
    {                                                                                                         \
        if (!host || host->abi_version != ::gwr::sdk::kAbiVersion) return nullptr;                           \
        if (std::string_view(host->imgui_version) != IMGUI_VERSION) return nullptr;                           \
        ::gwr::sdk::g_host = host;                                                                            \
        ImGui::SetAllocatorFunctions(host->imgui_alloc, host->imgui_free, host->imgui_alloc_user_data);      \
        ImGui::SetCurrentContext(host->imgui_context);                                                        \
        return new ModuleClass();                                                                             \
    }
