#pragma once

#include <gwr/ui/TileView.h>

#include <string>
#include <string_view>

namespace gwr::core {

class ModuleManager;

// In-game version of the launcher: the same tiles, plus each module's own settings.
class SettingsWindow {
public:
    void Open(std::string_view module_id);
    void Draw(ModuleManager& modules);
    [[nodiscard]] bool IsOpen() const { return open_; }

private:
    void DrawGeneral(ModuleManager& modules);

    bool open_ = false;
    bool focus_ = false;
    bool filter_loaded_ = false;
    ui::TileViewState tiles_;
    std::string hotkey_text_;
    std::string hotkey_error_;
};

}
