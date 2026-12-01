#pragma once

namespace gwr::core {

class ModuleManager;

// The Ctrl+F12 bar: slides in at the top edge of the game window and shows one
// icon per enabled module. Click = show/hide (widgets) or open/close (windows),
// right click = settings of that module.
class TopBar {
public:
    void Draw(ModuleManager& modules, bool open);
    [[nodiscard]] float Height() const { return visible_height_; }

private:
    float slide_ = 0.0f;  // 0 = hidden, 1 = fully shown
    float visible_height_ = 0.0f;
};

}
