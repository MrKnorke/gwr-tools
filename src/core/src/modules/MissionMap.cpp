// Port of the overlay part of GWToolbox++ MissionMapWidget (MIT): agents and your
// compass range drawn onto the game's mission map (U), click an agent to target it.
#include "BuiltinModules.h"
#include "game/GameText.h"
#include "game/MapGeometry.h"

#include <gwr/sdk/Widget.h>
#include <gwr/ui/Widgets.h>

#include <GWCA/Constants/Constants.h>
#include <GWCA/Context/GameplayContext.h>
#include <GWCA/GameEntities/Agent.h>
#include <GWCA/GameEntities/Map.h>
#include <GWCA/Managers/AgentMgr.h>
#include <GWCA/Managers/GameThreadMgr.h>
#include <GWCA/Managers/MapMgr.h>
#include <GWCA/Managers/UIMgr.h>

#include <cmath>

namespace gwr::core {

inline namespace missionmap_impl {

namespace mg = map_geometry;

struct MissionMapSettings {
    bool show_agents = true;
    bool show_allies = true;
    bool show_range = true;
    bool click_to_target = true;
    float dot_size = 3.0f;
};

class MissionMap final : public sdk::ModuleBase<MissionMapSettings> {
public:
    MissionMap() : ModuleBase("mission_map") {}

    void __cdecl Draw(bool* visible) override
    {
        if (!*visible || GW::Map::GetInstanceType() != GW::Constants::InstanceType::Explorable) return;
        const auto* ctx = GW::Map::GetMissionMapContext();
        const auto* gameplay = GW::GetGameplayContext();
        if (!ctx || !gameplay) return;
        GW::UI::Frame* frame = GW::UI::GetFrameById(ctx->frame_id);
        if (!frame || !frame->IsVisible()) return;
        GW::UI::Frame* root = GW::UI::GetRootFrame();
        const auto* vp = ImGui::GetMainViewport();
        const auto tl = frame->position.GetContentTopLeft(root);
        const auto br = frame->position.GetContentBottomRight(root);
        if (!std::isfinite(tl.x) || br.x <= tl.x) return;
        const ImVec2 min(tl.x + vp->Pos.x, tl.y + vp->Pos.y), max(br.x + vp->Pos.x, br.y + vp->Pos.y);
        const auto scale = frame->position.GetViewportScale(root);
        const float zoom = gameplay->mission_map_zoom;
        const GW::Vec2f pan = ctx->h003c ? ctx->h003c->mission_map_pan_offset : GW::Vec2f{0, 0};
        const ImVec2 center((min.x + max.x) / 2, (min.y + max.y) / 2);
        const auto* me = GW::Agents::GetControlledCharacter();

        // The world-map bounds of some maps don't line up with their game coordinates, so
        // anchoring every agent through GamePosToWorldMap drifts off the game's own markers.
        // Like GWToolbox, anchor on the game's player marker (h003c->player_mission_map_pos)
        // and place everything else by its game-space offset from us (96 gwinches per unit).
        const bool anchored = ctx->h003c && me && GW::Agents::GetObservingId() == me->agent_id;
        const GW::Vec2f anchor_w = anchored ? ctx->h003c->player_mission_map_pos : GW::Vec2f{0, 0};
        auto to_screen = [&](float gx, float gy, ImVec2* out) {
            ImVec2 w;
            if (anchored) {
                if (!std::isfinite(gx) || !std::isfinite(gy)) return false;
                w = ImVec2(anchor_w.x + (gx - me->pos.x) / 96.0f, anchor_w.y - (gy - me->pos.y) / 96.0f);
            }
            else if (!mg::GamePosToWorldMap(gx, gy, &w)) {
                return false;
            }
            *out = ImVec2((w.x - pan.x) * scale.x * zoom + center.x, (w.y - pan.y) * scale.y * zoom + center.y);
            return true;
        };

        auto* d = ImGui::GetBackgroundDrawList();
        d->PushClipRect(min, max, true);
        ImVec2 me_s;
        if (settings_.show_range && me && to_screen(me->pos.x, me->pos.y, &me_s)) {
            const float r = GW::Constants::Range::Compass / 96.0f * scale.x * zoom;
            d->AddCircle(me_s, r, IM_COL32(255, 255, 255, 70), 96, 1.5f);
        }
        uint32_t hovered = 0;
        float best = 10.0f * 10.0f;
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        if (settings_.show_agents) {
            for (const auto& a : mg::Agents()) {
                if (a.kind == mg::AgentKind::Item || a.kind == mg::AgentKind::Gadget || a.kind == mg::AgentKind::Dead) continue;
                if (!settings_.show_allies && (a.kind == mg::AgentKind::Ally || a.kind == mg::AgentKind::Npc || a.kind == mg::AgentKind::Spirit ||
                                               a.kind == mg::AgentKind::Minion)) continue;
                ImVec2 s;
                if (!to_screen(a.x, a.y, &s)) continue;
                const float r = a.boss ? settings_.dot_size * 1.6f : settings_.dot_size;
                d->AddCircleFilled(s, r, mg::KindColor(a.kind));
                if (a.kind == mg::AgentKind::Target) d->AddCircle(s, r * 2, mg::KindColor(a.kind), 0, 1.5f);
                const float dx = s.x - mouse.x, dy = s.y - mouse.y;
                if (a.kind != mg::AgentKind::Self && dx * dx + dy * dy < best) {
                    best = dx * dx + dy * dy;
                    hovered = a.agent_id;
                }
            }
        }
        d->PopClipRect();

        const bool inside = mouse.x >= min.x && mouse.y >= min.y && mouse.x <= max.x && mouse.y <= max.y;
        if (!inside) return;
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) press_ = mouse;
        if (hovered) {
            const auto& name = game_text::AgentName(hovered);
            if (!name.empty() && name != " ") ImGui::SetTooltip("%s", name.c_str());
        }
        if (settings_.click_to_target && hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
            const float dx = mouse.x - press_.x, dy = mouse.y - press_.y;
            if (dx * dx + dy * dy < 25.0f) GW::GameThread::Enqueue([hovered] { GW::Agents::ChangeTarget(hovered); });
        }
    }

    void __cdecl DrawSettings() override
    {
        bool c = ImGui::Checkbox("Show agents", &settings_.show_agents);
        c |= ImGui::Checkbox("Include allies and NPCs", &settings_.show_allies);
        c |= ImGui::Checkbox("Compass range around you", &settings_.show_range);
        c |= ImGui::Checkbox("Click an agent to target it", &settings_.click_to_target);
        c |= ImGui::SliderFloat("Dot size", &settings_.dot_size, 1.5f, 8.0f, "%.1f");
        ImGui::TextDisabled("Open the mission map with U in an explorable area.");
        if (c) RequestSave();
    }

private:
    ImVec2 press_{};
};

}

sdk::IModule* CreateMissionMap()
{
    return new MissionMap();
}

}
