#pragma once

#include <gwr/Catalog.h>
#include <gwr/Profile.h>
#include <gwr/sdk/Module.h>

#include <Windows.h>

#include <chrono>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace gwr::core {

// Owns the catalog, the shared profile and every loaded module (built-in or plugin DLL).
// Keeps profile.json in sync with the launcher in both directions.
class ModuleManager {
public:
    using Clock = std::chrono::steady_clock;

    void Initialize(const sdk::HostApi* host);
    void Shutdown();

    void Update(float delta_seconds);  // game thread
    void Draw();                       // render thread, inside the ImGui frame
    bool WndProc(UINT message, WPARAM wparam, LPARAM lparam);
    void Tick();                       // saves and reloads files, call once per frame

    [[nodiscard]] Profile& GetProfile() { return profile_; }
    [[nodiscard]] const std::vector<ModuleInfo>& Catalog() const { return catalog_; }
    [[nodiscard]] std::recursive_mutex& Mutex() { return mutex_; }

    void MarkProfileDirty();
    void ApplyProfile();
    void RequestSave(std::string_view id);

    [[nodiscard]] sdk::IModule* Find(std::string_view id);
    [[nodiscard]] std::string ErrorFor(std::string_view id) const;
    [[nodiscard]] bool IsPaused(const ModuleInfo& info) const;

private:
    struct Loaded {
        const ModuleInfo* info = nullptr;
        sdk::IModule* module = nullptr;
        HMODULE dll = nullptr;
        bool settings_dirty = false;
    };

    void Load(const ModuleInfo& info);
    void Unload(const std::string& id);
    void SaveModuleSettings(Loaded& loaded);
    void ReloadProfileIfChanged();

    const sdk::HostApi* host_ = nullptr;
    std::recursive_mutex mutex_;
    std::vector<ModuleInfo> catalog_;
    Profile profile_;
    std::map<std::string, Loaded> loaded_;
    std::map<std::string, std::string> errors_;

    long long profile_stamp_ = 0;
    bool profile_dirty_ = false;
    Clock::time_point profile_dirty_since_{};
    Clock::time_point next_check_{};
    Clock::time_point next_settings_save_{};
};

}
