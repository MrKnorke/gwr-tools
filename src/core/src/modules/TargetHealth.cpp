#include "BuiltinModules.h"

#include <gwr/sdk/Widget.h>
#include <gwr/ui/Theme.h>

#include <GWCA/GameEntities/Agent.h>
#include <GWCA/Managers/AgentMgr.h>

#include <algorithm>
#include <cmath>
#include <format>

namespace gwr::core {

inline namespace targethealth_impl {

struct TargetHealthSettings {
    bool show_bar = true;
    bool show_absolute = true;
    float size = 22.0f;
    float bar_width = 180.0f;
};

class TargetHealth final : public sdk::ModuleBase<TargetHealthSettings> {
public:
    TargetHealth() : ModuleBase("target_health") {}

    void __cdecl Draw(bool* visible) override
    {
        if (!*visible) return;
        const GW::AgentLiving* target = GW::Agents::GetTargetAsAgentLiving();
        if (!target && !sdk::LayoutMode()) return;

        const float hp = target ? std::clamp(target->hp, 0.0f, 1.0f) : 1.0f;
        std::string text = std::format("{:.0f} %", hp * 100.0f);
        if (target && settings_.show_absolute && target->max_hp > 0) {
            text += std::format("   {} / {}", static_cast<int>(std::round(hp * static_cast<float>(target->max_hp))), target->max_hp);
        }
        if (!target) text = "No target";

        const auto* vp = ImGui::GetMainViewport();
        if (sdk::BeginWidget("Target Health##gwr", ImVec2(vp->Size.x * 0.5f - 90.0f, 150.0f))) {
            const ImU32 color = hp > 0.5f ? ui::color::Success : hp > 0.25f ? ui::color::Warning : ui::color::Error;
            sdk::OutlinedText(sdk::Host().font_bold, settings_.size, color, text.c_str());
            if (settings_.show_bar) {
                const ImVec2 p = ImGui::GetCursorScreenPos();
                const float w = settings_.bar_width * sdk::Scale();
                const float h = 6.0f * sdk::Scale();
                auto* draw = ImGui::GetWindowDrawList();
                draw->AddRectFilled(p, ImVec2(p.x + w, p.y + h), IM_COL32(0, 0, 0, 160), h * 0.5f);
                draw->AddRectFilled(p, ImVec2(p.x + w * hp, p.y + h), color, h * 0.5f);
                ImGui::Dummy(ImVec2(w, h));
            }
        }
        sdk::EndWidget();
    }

    void __cdecl DrawSettings() override
    {
        bool changed = ImGui::Checkbox("Show health bar", &settings_.show_bar);
        changed |= ImGui::Checkbox("Show absolute HP (when the game reports it)", &settings_.show_absolute);
        changed |= ImGui::SliderFloat("Text size", &settings_.size, 12.0f, 64.0f, "%.0f px");
        changed |= ImGui::SliderFloat("Bar width", &settings_.bar_width, 60.0f, 600.0f, "%.0f px");
        if (changed) RequestSave();
    }
};

}

sdk::IModule* CreateTargetHealth()
{
    return new TargetHealth();
}

}
