#include "BuiltinModules.h"

#include <gwr/sdk/Widget.h>
#include <gwr/ui/Theme.h>

#include <GWCA/Constants/Constants.h>
#include <GWCA/Managers/MapMgr.h>

#include <format>

namespace gwr::core {

inline namespace instancetimer_impl {

struct InstanceTimerSettings {
    bool milliseconds = false;
    bool hide_in_outposts = false;
    float size = 30.0f;
};

class InstanceTimer final : public sdk::ModuleBase<InstanceTimerSettings> {
public:
    InstanceTimer() : ModuleBase("instance_timer") {}

    void __cdecl Draw(bool* visible) override
    {
        if (!*visible || !GW::Map::GetIsMapLoaded()) return;
        const auto type = GW::Map::GetInstanceType();
        if (type == GW::Constants::InstanceType::Loading) return;
        if (settings_.hide_in_outposts && type == GW::Constants::InstanceType::Outpost && !sdk::LayoutMode()) return;

        const uint32_t ms = GW::Map::GetInstanceTime();
        const uint32_t s = ms / 1000;
        std::string text = s >= 3600 ? std::format("{}:{:02}:{:02}", s / 3600, (s / 60) % 60, s % 60)
                                     : std::format("{:02}:{:02}", s / 60, s % 60);
        if (settings_.milliseconds) text += std::format(".{:03}", ms % 1000);

        const auto* vp = ImGui::GetMainViewport();
        if (sdk::BeginWidget("Instance Timer##gwr", ImVec2(vp->Size.x * 0.5f - 60.0f, 110.0f))) {
            sdk::OutlinedText(sdk::Host().font_bold, settings_.size, ui::color::Accent, text.c_str());
        }
        sdk::EndWidget();
    }

    void __cdecl DrawSettings() override
    {
        bool changed = ImGui::Checkbox("Show milliseconds", &settings_.milliseconds);
        changed |= ImGui::Checkbox("Hide in outposts", &settings_.hide_in_outposts);
        changed |= ImGui::SliderFloat("Size", &settings_.size, 12.0f, 72.0f, "%.0f px");
        if (changed) RequestSave();
    }
};

}

sdk::IModule* CreateInstanceTimer()
{
    return new InstanceTimer();
}

}
