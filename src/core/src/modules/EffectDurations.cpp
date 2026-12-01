// Port of GWToolbox++ EffectsMonitorWidget (MIT): remaining time written onto the
// game's effect icons, vanquish counter on the Hard Mode icon, and the fix for the
// aspect effects of Urgoz/Deep that report no duration.
#include "BuiltinModules.h"

#include <gwr/sdk/Widget.h>
#include <gwr/ui/Widgets.h>

#include <GWCA/Constants/Constants.h>
#include <GWCA/Constants/Skills.h>
#include <GWCA/GameEntities/Skill.h>
#include <GWCA/Managers/EffectMgr.h>
#include <GWCA/Managers/MapMgr.h>
#include <GWCA/Managers/MemoryMgr.h>
#include <GWCA/Managers/UIMgr.h>

#include <algorithm>
#include <format>
#include <unordered_map>

namespace gwr::core {

inline namespace effectdurations_impl {

struct EffectDurationsSettings {
    float font_size = 18.0f;
    uint32_t color_text = IM_COL32_WHITE;
    uint32_t color_background = IM_COL32(0, 0, 0, 128);
    uint32_t color_shadow = IM_COL32_BLACK;
    int decimal_threshold = 600;
    int only_under_seconds = 3600;
    bool round_up = true;
    bool show_vanquish_counter = true;
};

class EffectDurations final : public sdk::ModuleBase<EffectDurationsSettings> {
public:
    EffectDurations() : ModuleBase("effect_durations") {}

    void __cdecl Initialize() override
    {
        GW::UI::RegisterUIMessageCallback(&effect_add_entry_, GW::UI::UIMessage::kEffectAdd,
                                          [this](GW::HookStatus*, GW::UI::UIMessage, void* wparam, void*) { OnEffectAdd(wparam); }, -0x6000);
    }

    void __cdecl Terminate() override { GW::UI::RemoveUIMessageCallback(&effect_add_entry_); }

    void __cdecl Update(float delta) override
    {
        timer_ += delta;
        if (timer_ < 1.0f / 30.0f) return;
        timer_ = 0.0f;
        // Aspects (Urgoz's Warren, The Deep) come without a duration; they tick in 30 second cycles.
        for (auto it = aspect_started_.begin(); it != aspect_started_.end();) {
            auto* effect = GW::Effects::GetPlayerEffectBySkillId(static_cast<GW::Constants::SkillID>(it->first));
            if (!effect) {
                it = aspect_started_.erase(it);
                continue;
            }
            if (!effect->duration || effect->GetTimeElapsed() / 1000.0f > effect->duration) {
                const auto now = GW::MemoryMgr::GetSkillTimer();
                const long diff = static_cast<long>((now - it->second) / 1000);
                long duration = 30 - diff % 30;
                if (diff > 100) duration = std::min(duration, 30 - (diff - 100) % 30);
                if (diff > 200) duration = std::min(duration, 30 - (diff - 200) % 30);
                effect->timestamp = now;
                effect->duration = static_cast<float>(duration);
            }
            ++it;
        }
    }

    void __cdecl Draw(bool* visible) override
    {
        if (!*visible) return;
        GW::UI::Frame* effects_frame = GW::UI::GetFrameByLabel(L"Effects");
        if (!effects_frame) return;
        auto* draw = ImGui::GetBackgroundDrawList();

        if (settings_.show_vanquish_counter) {
            if (const auto* hard_mode = GW::UI::GetChildFrame(effects_frame, 1)) {
                if (const auto left = GW::Map::GetFoesToKill()) {
                    const auto killed = GW::Map::GetFoesKilled();
                    DrawOnFrame(draw, std::format("{}/{}", killed, killed + left), hard_mode);
                }
            }
        }

        const auto* effects = GW::Effects::GetPlayerEffects();
        if (!effects) return;
        std::vector<std::pair<GW::Constants::SkillID, DWORD>> longest;
        for (const auto& effect : *effects) {
            if (effect.duration <= 0) continue;
            const auto remaining = effect.GetTimeRemaining();
            if (remaining <= 0) continue;
            const auto found = std::ranges::find(longest, effect.skill_id, &std::pair<GW::Constants::SkillID, DWORD>::first);
            if (found == longest.end()) longest.emplace_back(effect.skill_id, remaining);
            else found->second = std::max(found->second, remaining);
        }
        for (const auto& [skill_id, remaining] : longest) {
            const auto* frame = GW::UI::GetChildFrame(effects_frame, static_cast<uint32_t>(skill_id) + 0x4);
            if (!frame) continue;
            const auto text = UptimeText(static_cast<int>(remaining));
            if (!text.empty()) DrawOnFrame(draw, text, frame);
        }
    }

    void __cdecl DrawSettings() override
    {
        auto& s = settings_;
        bool c = false;
        c |= ImGui::SliderFloat("Text size", &s.font_size, 12.0f, 48.0f, "%.0f");
        c |= ui::ColorEdit("Text", &s.color_text);
        ImGui::SameLine();
        c |= ui::ColorEdit("Shadow", &s.color_shadow);
        ImGui::SameLine();
        c |= ui::ColorEdit("Background", &s.color_background);
        c |= ImGui::InputInt("Hide durations over (s)", &s.only_under_seconds);
        c |= ImGui::InputInt("Decimals below (ms)", &s.decimal_threshold);
        c |= ImGui::Checkbox("Round up whole seconds", &s.round_up);
        c |= ImGui::Checkbox("Vanquish counter on the Hard Mode icon", &s.show_vanquish_counter);
        if (c) RequestSave();
    }

private:
    void OnEffectAdd(void* wparam)
    {
        const auto* packet = static_cast<GW::UI::UIPacket::kEffectAdd*>(wparam);
        if (!packet || !packet->effect) return;
        switch (packet->effect->skill_id) {
        case GW::Constants::SkillID::Aspect_of_Exhaustion:
        case GW::Constants::SkillID::Aspect_of_Depletion_energy_loss:
        case GW::Constants::SkillID::Scorpion_Aspect:
            aspect_started_.try_emplace(static_cast<uint32_t>(packet->effect->skill_id), GW::MemoryMgr::GetSkillTimer());
            break;
        default:
            break;
        }
    }

    std::string UptimeText(int ms) const
    {
        ms = std::abs(ms);
        if (ms > settings_.only_under_seconds * 1000) return {};
        if (ms >= settings_.decimal_threshold) {
            if (settings_.round_up) ms += 1000;
            return std::to_string(ms / 1000);
        }
        return std::format("{:.1f}", ms / 1000.0);
    }

    void DrawOnFrame(ImDrawList* draw, const std::string& text, const GW::UI::Frame* frame) const
    {
        const auto* vp = ImGui::GetMainViewport();
        auto br = frame->position.GetBottomRightOnScreen();
        const auto size = frame->position.GetSizeOnScreen();
        br.x += vp->Pos.x;
        br.y += vp->Pos.y;
        ImFont* font = sdk::Host().font_bold;
        float font_size = settings_.font_size;
        ImGui::PushFont(font, font_size);
        ImVec2 ts = ImGui::CalcTextSize(text.c_str());
        ImGui::PopFont();
        if (ts.x > size.x && ts.x > 0) {
            const float k = size.x / ts.x;
            font_size *= k;
            ts = ImVec2(ts.x * k, ts.y * k);
        }
        const ImVec2 pos(br.x - ts.x, br.y - ts.y);
        if (settings_.color_background >> IM_COL32_A_SHIFT) draw->AddRectFilled(pos, ImVec2(br.x, br.y), settings_.color_background);
        if (settings_.color_shadow >> IM_COL32_A_SHIFT) draw->AddText(font, font_size, ImVec2(pos.x + 1, pos.y + 1), settings_.color_shadow, text.c_str());
        draw->AddText(font, font_size, pos, settings_.color_text, text.c_str());
    }

    GW::HookEntry effect_add_entry_;
    std::unordered_map<uint32_t, DWORD> aspect_started_;
    float timer_ = 0.0f;
};

}

sdk::IModule* CreateEffectDurations()
{
    return new EffectDurations();
}

}
