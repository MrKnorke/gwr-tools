// Minimap in the spirit of GWToolbox++ Minimap (MIT): walkable area, agents by type,
// range circles, rotation with the camera, mouse wheel zoom and click to target.
// Drawn with ImGui instead of GWToolbox's own Direct3D renderers.
#include "BuiltinModules.h"
#include "game/GameText.h"
#include "game/MapGeometry.h"

#include <gwr/sdk/Widget.h>
#include <gwr/ui/Theme.h>
#include <gwr/ui/Widgets.h>

#include <GWCA/Constants/Constants.h>
#include <GWCA/GameEntities/Agent.h>
#include <GWCA/Managers/AgentMgr.h>
#include <GWCA/Managers/CameraMgr.h>
#include <GWCA/Managers/GameThreadMgr.h>
#include <GWCA/Managers/MapMgr.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace gwr::core {

inline namespace minimap_impl {

namespace mg = map_geometry;

struct MinimapSettings {
    float range = 2500.0f;  // gwinches from center to edge
    bool rotate_with_camera = true;
    bool show_pathing = true;
    bool show_ranges = true;
    bool show_items = true;
    bool show_gadgets = false;
    bool click_to_target = true;
    float dot_size = 3.5f;
    uint32_t background = IM_COL32(10, 12, 16, 190);
    uint32_t pathing = IM_COL32(80, 86, 100, 150);
};

class Minimap final : public sdk::ModuleBase<MinimapSettings> {
public:
    Minimap() : ModuleBase("minimap") {}

    void __cdecl Draw(bool* visible) override
    {
        if (!*visible || GW::Map::GetInstanceType() == GW::Constants::InstanceType::Loading) return;
        const auto* me = GW::Agents::GetControlledCharacter();
        if (!me) return;

        const bool layout = sdk::LayoutMode();
        const auto* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x - 330, vp->Pos.y + 60), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(300, 300), ImGuiCond_FirstUseEver);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, layout ? 1.0f : 0.0f);
        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                                       ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoFocusOnAppearing |
                                       ImGuiWindowFlags_NoBringToFrontOnFocus | (layout ? 0 : ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize);
        if (ImGui::Begin("Minimap##gwr", nullptr, flags)) DrawMap(me);
        ImGui::End();
        ImGui::PopStyleVar(2);
    }

    void __cdecl DrawSettings() override
    {
        auto& s = settings_;
        bool c = false;
        c |= ImGui::SliderFloat("Visible range", &s.range, 500.0f, 10000.0f, "%.0f gwinches");
        c |= ImGui::Checkbox("Rotate with the camera", &s.rotate_with_camera);
        c |= ImGui::Checkbox("Walkable area", &s.show_pathing);
        c |= ImGui::Checkbox("Range circles (earshot, spellcast, compass)", &s.show_ranges);
        c |= ImGui::Checkbox("Items on the ground", &s.show_items);
        c |= ImGui::Checkbox("Gadgets (chests, signposts)", &s.show_gadgets);
        c |= ImGui::Checkbox("Click an agent to target it", &s.click_to_target);
        c |= ImGui::SliderFloat("Dot size", &s.dot_size, 1.5f, 8.0f, "%.1f");
        c |= ui::ColorEdit("Background", &s.background);
        ImGui::SameLine();
        c |= ui::ColorEdit("Walkable area", &s.pathing);
        ImGui::TextDisabled("Mouse wheel over the map zooms. Move/resize it while the Ctrl+F12 bar is open.");
        if (c) RequestSave();
    }

private:
    void DrawMap(const GW::AgentLiving* me)
    {
        const ImVec2 p0 = ImGui::GetWindowPos();
        const ImVec2 size = ImGui::GetWindowSize();
        const ImVec2 p1(p0.x + size.x, p0.y + size.y);
        const ImVec2 c(p0.x + size.x / 2, p0.y + size.y / 2);
        const float half = std::min(size.x, size.y) / 2;
        const float k = half / std::max(100.0f, settings_.range);
        const float theta = settings_.rotate_with_camera ? std::numbers::pi_v<float> / 2 - GW::CameraMgr::GetYaw() : 0.0f;
        const float cs = std::cos(theta), sn = std::sin(theta);
        auto to_screen = [&](float gx, float gy) {
            const float dx = gx - me->pos.x, dy = gy - me->pos.y;
            return ImVec2(c.x + (dx * cs - dy * sn) * k, c.y - (dx * sn + dy * cs) * k);
        };

        auto* d = ImGui::GetWindowDrawList();
        d->PushClipRect(p0, p1, true);
        d->AddRectFilled(p0, p1, settings_.background, 10.0f);

        if (settings_.show_pathing) {
            const float reach = settings_.range * 1.5f;
            for (const auto& t : mg::PathingMap()) {
                if (std::min(t.yt, t.yb) > me->pos.y + reach || std::max(t.yt, t.yb) < me->pos.y - reach) continue;
                if (std::min(t.xtl, t.xbl) > me->pos.x + reach || std::max(t.xtr, t.xbr) < me->pos.x - reach) continue;
                d->AddQuadFilled(to_screen(t.xtl, t.yt), to_screen(t.xtr, t.yt), to_screen(t.xbr, t.yb), to_screen(t.xbl, t.yb), settings_.pathing);
            }
        }
        if (settings_.show_ranges) {
            namespace R = GW::Constants::Range;
            for (const auto [r, col] : {std::pair{R::Earshot, IM_COL32(255, 255, 255, 60)}, std::pair{R::Spellcast, IM_COL32(120, 180, 255, 90)},
                                        std::pair{R::Compass, IM_COL32(255, 255, 255, 40)}}) {
                d->AddCircle(c, r * k, col, 64, 1.0f);
            }
        }

        const float dot = settings_.dot_size;
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        uint32_t hovered = 0;
        float hovered_d = 12.0f * 12.0f;
        for (const auto& a : mg::Agents()) {
            if (a.kind == mg::AgentKind::Item && !settings_.show_items) continue;
            if (a.kind == mg::AgentKind::Gadget && !settings_.show_gadgets) continue;
            const ImVec2 s = to_screen(a.x, a.y);
            if (s.x < p0.x - 10 || s.y < p0.y - 10 || s.x > p1.x + 10 || s.y > p1.y + 10) continue;
            const ImU32 col = mg::KindColor(a.kind);
            switch (a.kind) {
            case mg::AgentKind::Self: {
                const float ang = me->rotation_angle + theta;
                const ImVec2 tip(s.x + std::cos(ang) * dot * 3, s.y - std::sin(ang) * dot * 3);
                const ImVec2 l(s.x + std::cos(ang + 2.5f) * dot * 2, s.y - std::sin(ang + 2.5f) * dot * 2);
                const ImVec2 r(s.x + std::cos(ang - 2.5f) * dot * 2, s.y - std::sin(ang - 2.5f) * dot * 2);
                d->AddTriangleFilled(tip, l, r, col);
                break;
            }
            case mg::AgentKind::Item:
            case mg::AgentKind::Gadget:
                d->AddRectFilled(ImVec2(s.x - dot * 0.6f, s.y - dot * 0.6f), ImVec2(s.x + dot * 0.6f, s.y + dot * 0.6f), col);
                break;
            case mg::AgentKind::Target:
                d->AddCircleFilled(s, dot * 1.2f, col);
                d->AddCircle(s, dot * 2.2f, col, 0, 1.5f);
                break;
            default:
                d->AddCircleFilled(s, a.boss ? dot * 1.5f : dot, col);
                if (a.boss) d->AddCircle(s, dot * 1.9f, IM_COL32(255, 255, 255, 160));
                break;
            }
            const float dx = s.x - mouse.x, dy = s.y - mouse.y;
            if (a.kind != mg::AgentKind::Self && dx * dx + dy * dy < hovered_d) {
                hovered_d = dx * dx + dy * dy;
                hovered = a.agent_id;
            }
        }
        d->PopClipRect();

        ImGui::SetCursorScreenPos(p0);
        ImGui::InvisibleButton("##minimap", size);
        if (ImGui::IsItemHovered()) {
            const float wheel = ImGui::GetIO().MouseWheel;
            if (wheel != 0) {
                settings_.range = std::clamp(settings_.range * (wheel > 0 ? 0.85f : 1.18f), 500.0f, 10000.0f);
                RequestSave();
            }
            if (hovered) {
                const auto& name = game_text::AgentName(hovered);
                if (!name.empty() && name != " ") ImGui::SetTooltip("%s", name.c_str());
            }
        }
        if (settings_.click_to_target && hovered && ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
            GW::GameThread::Enqueue([hovered] { GW::Agents::ChangeTarget(hovered); });
        }
    }
};

}

sdk::IModule* CreateMinimap()
{
    return new Minimap();
}

}
