// Port of GWToolbox++ WorldMapWidget (MIT) for the world map (M):
//  - reveal all outposts and explored areas (the same two memory patches as GWToolbox,
//    reverted when the module is turned off),
//  - quest markers (click one to make it your active quest),
//  - elite skill capture locations, filterable by profession and campaign; hovering a boss
//    shows every skill it uses (capturable with Signet of Capture) and its drops from the wiki,
//  - outpost names, locked areas, your position, Ctrl+click a name to travel.
#include "BuiltinModules.h"
#include "WorldMapEliteData.h"
#include "game/GameText.h"
#include "game/MapGeometry.h"
#include "game/PartyWindow.h"
#include "game/WikiCache.h"

#include <gwr/sdk/Widget.h>
#include <gwr/ui/Theme.h>
#include <gwr/ui/Widgets.h>

#include <GWCA/Constants/Constants.h>
#include <GWCA/Constants/Maps.h>
#include <GWCA/GameEntities/Agent.h>
#include <GWCA/GameEntities/Map.h>
#include <GWCA/GameEntities/Quest.h>
#include <GWCA/GameEntities/Skill.h>
#include <GWCA/Managers/AgentMgr.h>
#include <GWCA/Managers/GameThreadMgr.h>
#include <GWCA/Managers/MapMgr.h>
#include <GWCA/Managers/QuestMgr.h>
#include <GWCA/Managers/SkillbarMgr.h>
#include <GWCA/Managers/UIMgr.h>
#include <GWCA/Utilities/MemoryPatcher.h>
#include <GWCA/Utilities/Scanner.h>

#include <cmath>
#include <format>
#include <map>
#include <numbers>
#include <unordered_map>

namespace gwr::core {

inline namespace worldmap_impl {

namespace mg = map_geometry;
using GW::Constants::MapID;

constexpr const char* kProfessionShort[] = {"Any", "W", "R", "Mo", "N", "Me", "E", "A", "Rt", "P", "D"};
constexpr const char* kCampaigns[] = {"Core", "Prophecies", "Factions", "Nightfall"};
constexpr uint32_t kLastSkillId = static_cast<uint32_t>(GW::Constants::SkillID::Dhuums_Covenant_Broken);

ImVec4 Vec4(ImU32 c)
{
    return ImGui::ColorConvertU32ToFloat4(c);
}

struct WorldMapSettings {
    bool reveal_all = true;
    bool show_outpost_names = true;
    bool show_explorable_names = false;
    bool highlight_locked = true;
    bool show_player = true;
    bool ctrl_click_travel = true;
    bool show_quests = true;
    bool show_elites = false;
    bool hide_captured_elites = true;
    bool elite_wiki_details = true;
    uint32_t elite_professions = 0x7FF;  // bit per profession 0..10
    uint32_t elite_campaigns = 0xF;      // Core, Prophecies, Factions, Nightfall
    uint32_t locked_color = IM_COL32(255, 60, 60, 40);
};

bool IsOutpost(const GW::AreaInfo* info)
{
    switch (info->type) {
    case GW::RegionType::City:
    case GW::RegionType::Challenge:
    case GW::RegionType::CompetitiveMission:
    case GW::RegionType::CooperativeMission:
    case GW::RegionType::EliteMission:
    case GW::RegionType::MissionOutpost:
    case GW::RegionType::Outpost: return true;
    default: return false;
    }
}

// Where GW puts a map's marker: its icon, else the centre of its name label.
ImVec2 MarkerPoint(const GW::AreaInfo* info)
{
    if (info->x && info->y) return ImVec2(static_cast<float>(info->x), static_cast<float>(info->y));
    if (info->icon_start_x && info->icon_start_y) {
        return ImVec2(info->icon_start_x + (info->icon_end_x - info->icon_start_x) / 2.0f, info->icon_start_y + (info->icon_end_y - info->icon_start_y) / 2.0f);
    }
    return ImVec2(info->icon_start_x_dupe + (info->icon_end_x_dupe - info->icon_start_x_dupe) / 2.0f,
                  info->icon_start_y_dupe + (info->icon_end_y_dupe - info->icon_start_y_dupe) / 2.0f);
}

// Replaces the game's "which carto areas has this character explored" lookup while revealing.
uint32_t __cdecl AllCartographyFlags(uint32_t, uint32_t, uint32_t, uint32_t)
{
    return 0xFFFFFFFF;
}

void Star(ImDrawList* d, ImVec2 c, float r, float rotation, ImU32 fill, ImU32 outline)
{
    ImVec2 pts[10];
    for (int i = 0; i < 10; ++i) {
        const float a = rotation - std::numbers::pi_v<float> / 2 + i * std::numbers::pi_v<float> / 5;
        const float rr = i % 2 ? r * 0.45f : r;
        pts[i] = ImVec2(c.x + std::cos(a) * rr, c.y + std::sin(a) * rr);
    }
    for (int i = 0; i < 10; i += 2) {
        d->AddTriangleFilled(c, pts[i], pts[(i + 1) % 10], fill);
        d->AddTriangleFilled(c, pts[i], pts[(i + 9) % 10], fill);
    }
    d->AddPolyline(pts, 10, outline, 1.5f, ImDrawFlags_Closed);
}

class WorldMap final : public sdk::ModuleBase<WorldMapSettings> {
public:
    WorldMap() : ModuleBase("world_map") {}

    void __cdecl Initialize() override
    {
        if (const uintptr_t a = GW::Scanner::Find("\x8b\x45\xfc\xf7\x40\x10\x00\x00\x01\x00", "xxxxxxxxxx", 0xa)) outposts_patch_.SetPatch(a, "\xeb", 1);
        if (const uintptr_t a = GW::Scanner::Find("\x8b\xd8\x83\xc4\x10\x8b\xcb\x8b\xf3\xd1\xe9", "xxxxxxxxxxx", -0x5)) {
            carto_patch_.SetRedirect(a, reinterpret_cast<void*>(&AllCartographyFlags));
        }
        if (!outposts_patch_.IsValid() || !carto_patch_.IsValid()) {
            sdk::Log(sdk::LogLevel::Warn, id_, "world map reveal patches not found for this game version");
        }
        initialized_ = true;
        ApplyReveal();
    }

    void __cdecl Terminate() override
    {
        wiki_.Join();
        outposts_patch_.Reset();
        carto_patch_.Reset();
        if (revealed_) Redraw();
        initialized_ = false;
        revealed_ = false;
    }

    void OnSettingsLoaded() override
    {
        if (initialized_) ApplyReveal();
    }

    void __cdecl Draw(bool* visible) override
    {
        if (!*visible || !GW::UI::GetIsWorldMapShowing()) return;
        ctx_ = GW::Map::GetWorldMapContext();
        if (!ctx_) return;
        GW::UI::Frame* frame = GW::UI::GetFrameById(ctx_->frame_id);
        if (!frame || !frame->IsVisible()) return;
        GW::UI::Frame* root = GW::UI::GetRootFrame();
        const auto* vp = ImGui::GetMainViewport();
        const auto tl = frame->position.GetContentTopLeft(root);
        const auto br = frame->position.GetContentBottomRight(root);
        if (!std::isfinite(tl.x) || br.x <= tl.x) return;
        min_ = ImVec2(tl.x + vp->Pos.x, tl.y + vp->Pos.y);
        max_ = ImVec2(br.x + vp->Pos.x, br.y + vp->Pos.y);
        if (ctx_->bottom_right.x <= ctx_->top_left.x || ctx_->bottom_right.y <= ctx_->top_left.y) return;

        auto* d = ImGui::GetBackgroundDrawList();
        d->PushClipRect(min_, max_, true);
        tooltip_.clear();
        hovered_boss_ = nullptr;
        DrawAreas(d);
        if (settings_.show_elites) DrawElites(d);
        if (settings_.show_quests) DrawQuests(d);
        if (settings_.show_player) DrawPlayer(d);
        d->PopClipRect();
        if (!Inside(ImGui::GetIO().MousePos)) return;
        if (hovered_boss_) DrawBossTooltip(*hovered_boss_);
        else if (!tooltip_.empty()) ImGui::SetTooltip("%s", tooltip_.c_str());
    }

    void __cdecl DrawSettings() override
    {
        auto& s = settings_;
        bool c = false;
        if (ui::CheckboxHelp("Reveal all outposts and areas", &s.reveal_all,
                             "Shows every outpost and explorable area on the world map, also ones this character has not visited. "
                             "Same memory patch as GWToolbox; switched off again with this box or when the module is disabled.")) {
            ApplyReveal();
            c = true;
        }
        if (s.reveal_all && !(outposts_patch_.IsValid() && carto_patch_.IsValid())) {
            ImGui::TextColored(ui::ToVec4(ui::color::Warning), "Not available: the patch locations were not found in this game version.");
        }
        c |= ImGui::Checkbox("Names of outposts", &s.show_outpost_names);
        c |= ImGui::Checkbox("Names of explorable areas", &s.show_explorable_names);
        c |= ImGui::Checkbox("Highlight areas you have not unlocked", &s.highlight_locked);
        c |= ImGui::Checkbox("Mark your position", &s.show_player);
        c |= ImGui::Checkbox("Ctrl+click an outpost name to travel there", &s.ctrl_click_travel);
        c |= ImGui::Checkbox("Quest markers (click to make a quest active)", &s.show_quests);
        c |= ui::ColorEdit("Locked area color", &s.locked_color);

        ImGui::SeparatorText("Elite skill capture locations");
        c |= ImGui::Checkbox("Show elite bosses", &s.show_elites);
        ImGui::BeginDisabled(!s.show_elites);
        c |= ui::CheckboxHelp("Hide elites this character already has", &s.hide_captured_elites,
                              "Only checks skills of your current primary and secondary profession.");
        c |= ui::CheckboxHelp("Skills and drops from the wiki", &s.elite_wiki_details,
                              "Hovering a boss loads its page from wiki.guildwars.com (only the boss name is sent) and lists every skill "
                              "it uses - the ones you can take with Signet of Capture are highlighted - and the items it drops.");
        for (int p = 1; p <= 10; ++p) {
            if (p > 1) ImGui::SameLine();
            bool on = (s.elite_professions >> p) & 1;
            ImGui::PushStyleColor(ImGuiCol_CheckMark, party_window::ProfessionColor(static_cast<uint32_t>(p)));
            if (ImGui::Checkbox(std::format("{}##prof{}", kProfessionShort[p], p).c_str(), &on)) {
                s.elite_professions ^= 1u << p;
                c = true;
            }
            ImGui::PopStyleColor();
        }
        for (int i = 0; i < 4; ++i) {
            if (i) ImGui::SameLine();
            bool on = (s.elite_campaigns >> i) & 1;
            if (ImGui::Checkbox(kCampaigns[i], &on)) {
                s.elite_campaigns ^= 1u << i;
                c = true;
            }
        }
        ImGui::EndDisabled();
        ImGui::TextDisabled("Open the world map with M. Elite bosses are diamonds in profession colour; hover for skills, drops and notes.");
        if (c) RequestSave();
    }

private:
    [[nodiscard]] ImVec2 ToScreen(float wx, float wy) const
    {
        const float vw = ctx_->bottom_right.x - ctx_->top_left.x, vh = ctx_->bottom_right.y - ctx_->top_left.y;
        return ImVec2(min_.x + (wx - ctx_->top_left.x) / vw * (max_.x - min_.x), min_.y + (wy - ctx_->top_left.y) / vh * (max_.y - min_.y));
    }

    [[nodiscard]] bool Inside(ImVec2 p) const { return p.x >= min_.x && p.y >= min_.y && p.x <= max_.x && p.y <= max_.y; }

    [[nodiscard]] float PixelsPerUnit() const { return (max_.x - min_.x) / (ctx_->bottom_right.x - ctx_->top_left.x); }

    void ApplyReveal()
    {
        const bool want = settings_.reveal_all && outposts_patch_.IsValid() && carto_patch_.IsValid();
        if (want == revealed_) return;
        outposts_patch_.TogglePatch(want);
        carto_patch_.TogglePatch(want);
        revealed_ = want;
        Redraw();
    }

    // The world map caches what it shows; closing and reopening it picks up the patch.
    static void Redraw()
    {
        GW::GameThread::Enqueue([] {
            const auto* ctx = GW::Map::GetWorldMapContext();
            GW::UI::Frame* frame = ctx && GW::UI::GetIsWorldMapShowing() ? GW::UI::GetFrameById(ctx->frame_id) : nullptr;
            if (frame && GW::UI::DestroyUIComponent(frame)) GW::UI::Keypress(GW::UI::ControlAction_OpenWorldMap);
        });
    }

    void DrawAreas(ImDrawList* d)
    {
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        ImFont* font = sdk::Host().font_bold;
        const float font_size = ctx_->zoom >= 1.0f ? 14.0f : 11.0f;
        uint32_t clicked_map = 0;
        for (uint32_t id = 1; id < static_cast<uint32_t>(MapID::Count); ++id) {
            const auto* info = GW::Map::GetMapInfo(static_cast<MapID>(id));
            if (!info || info->continent != ctx_->continent || !info->name_id || !info->GetIsOnWorldMap() || info->GetIsPvP()) continue;
            const bool outpost = IsOutpost(info);
            const bool unlocked = GW::Map::GetIsMapUnlocked(static_cast<MapID>(id));
            if (settings_.highlight_locked && !unlocked && info->type == GW::RegionType::ExplorableZone) {
                ImVec2 bmin, bmax;
                if (mg::WorldMapBounds(id, &bmin, &bmax)) d->AddRectFilled(ToScreen(bmin.x, bmin.y), ToScreen(bmax.x, bmax.y), settings_.locked_color);
            }
            if (!(outpost ? settings_.show_outpost_names : settings_.show_explorable_names && info->type == GW::RegionType::ExplorableZone)) continue;
            if (!info->x && !info->y) continue;
            const auto& name = game_text::MapName(id);
            if (name.empty() || name == " ") continue;
            const ImVec2 s = ToScreen(static_cast<float>(info->x), static_cast<float>(info->y));
            ImGui::PushFont(font, font_size);
            const ImVec2 ts = ImGui::CalcTextSize(name.c_str());
            ImGui::PopFont();
            const ImVec2 pos(s.x - ts.x / 2, s.y + 10);
            const ImU32 col = !unlocked ? IM_COL32(200, 120, 120, 230) : outpost ? IM_COL32(255, 235, 170, 255) : IM_COL32(220, 220, 220, 220);
            d->AddText(font, font_size, ImVec2(pos.x + 1, pos.y + 1), IM_COL32(0, 0, 0, 220), name.c_str());
            d->AddText(font, font_size, pos, col, name.c_str());
            const bool over = mouse.x >= pos.x && mouse.x <= pos.x + ts.x && mouse.y >= pos.y && mouse.y <= pos.y + ts.y;
            if (over && outpost && unlocked && settings_.ctrl_click_travel) {
                d->AddRect(ImVec2(pos.x - 2, pos.y - 1), ImVec2(pos.x + ts.x + 2, pos.y + ts.y + 1), ui::color::Accent, 3.0f);
                tooltip_ = "Ctrl+click to travel to " + name;
                if (ImGui::GetIO().KeyCtrl && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) clicked_map = id;
            }
        }
        if (clicked_map) {
            GW::GameThread::Enqueue([clicked_map] { GW::Map::Travel(static_cast<MapID>(clicked_map)); });
            sdk::Toast(sdk::LogLevel::Info, "Travelling to " + game_text::MapName(clicked_map));
        }
    }

    void DrawPlayer(ImDrawList* d)
    {
        const auto* me = GW::Agents::GetControlledCharacter();
        const auto* here = GW::Map::GetMapInfo();
        ImVec2 w;
        if (!me || !here || here->continent != ctx_->continent || !mg::GamePosToWorldMap(me->pos.x, me->pos.y, &w)) return;
        const ImVec2 s = ToScreen(w.x, w.y);
        const float a = -me->rotation_angle;
        const ImVec2 tip(s.x + std::cos(a) * 11, s.y + std::sin(a) * 11);
        const ImVec2 l(s.x + std::cos(a + 2.5f) * 7, s.y + std::sin(a + 2.5f) * 7);
        const ImVec2 r(s.x + std::cos(a - 2.5f) * 7, s.y + std::sin(a - 2.5f) * 7);
        d->AddTriangleFilled(tip, l, r, IM_COL32_WHITE);
        d->AddCircle(s, 12, ui::color::Accent, 0, 2.0f);
    }

    void DrawQuests(ImDrawList* d)
    {
        GW::QuestLog* log = GW::QuestMgr::GetQuestLog();
        if (!log || !log->valid()) return;
        const auto active = GW::QuestMgr::GetActiveQuestId();
        const float rotation = static_cast<float>(ImGui::GetTime()) * 0.6f;
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        const auto current_map = GW::Map::GetMapID();
        GW::Constants::QuestID clicked{};
        bool any_clicked = false;
        for (GW::Quest& q : *log) {
            if (q.IsCompleted() && q.map_to == MapID::None) continue;
            const auto* to = GW::Map::GetMapInfo(q.map_to);
            if (!to || to->continent != ctx_->continent) continue;
            ImVec2 world;
            ImVec2 w;
            if (q.map_to == current_map && mg::GamePosToWorldMap(q.marker.x, q.marker.y, &w)) world = w;
            else world = MarkerPoint(to);
            if (world.x == 0 && world.y == 0) continue;
            const ImVec2 s = ToScreen(world.x, world.y);
            const bool is_active = q.quest_id == active;
            const float r = is_active ? 11.0f : 8.0f;
            Star(d, s, r, rotation, is_active ? IM_COL32(255, 210, 60, 255) : IM_COL32(255, 255, 255, 150), IM_COL32(40, 30, 0, 220));
            const float dx = mouse.x - s.x, dy = mouse.y - s.y;
            if (dx * dx + dy * dy <= r * r * 1.4f) {
                const auto& name = q.name ? game_text::Decode(q.name) : std::string{};
                tooltip_ = std::format("{}{}\n{}\nClick to make it your active quest", is_active ? "[Active] " : "", name.empty() ? "Quest" : name,
                                       game_text::MapName(static_cast<uint32_t>(q.map_to)));
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !is_active) {
                    clicked = q.quest_id;
                    any_clicked = true;
                }
            }
        }
        if (any_clicked) GW::GameThread::Enqueue([clicked] { GW::QuestMgr::SetActiveQuestId(clicked); });
    }

    void DrawElites(ImDrawList* d)
    {
        const auto* me = GW::Agents::GetControlledCharacter();
        const float size = std::lerp(6.0f, 11.0f, std::clamp(ctx_->zoom, 0.0f, 1.0f));
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        std::map<MapID, int> stacked;
        for (const auto& boss : world_map_data::elite_boss_locations) {
            const auto* info = GW::Map::GetMapInfo(boss.map_id);
            if (!info || info->continent != ctx_->continent) continue;
            const auto* skill = GW::SkillbarMgr::GetSkillConstantData(boss.skill_id);
            if (!skill) continue;
            const auto prof = static_cast<uint32_t>(skill->profession);
            const auto campaign = static_cast<uint32_t>(skill->campaign);
            if (prof < 11 && !((settings_.elite_professions >> prof) & 1)) continue;
            if (campaign < 4 && !((settings_.elite_campaigns >> campaign) & 1)) continue;
            if (settings_.hide_captured_elites && me &&
                (static_cast<uint32_t>(me->primary) == prof || static_cast<uint32_t>(me->secondary) == prof) && GW::SkillbarMgr::GetIsSkillLearnt(boss.skill_id)) {
                continue;
            }
            const ImU32 color = party_window::ProfessionColor(prof);
            auto draw = [&](ImVec2 world) {
                const ImVec2 s = ToScreen(world.x, world.y);
                d->AddQuadFilled(ImVec2(s.x, s.y - size), ImVec2(s.x + size, s.y), ImVec2(s.x, s.y + size), ImVec2(s.x - size, s.y), color);
                d->AddQuad(ImVec2(s.x, s.y - size), ImVec2(s.x + size, s.y), ImVec2(s.x, s.y + size), ImVec2(s.x - size, s.y), IM_COL32(0, 0, 0, 220), 1.5f);
                if (std::abs(mouse.x - s.x) + std::abs(mouse.y - s.y) <= size) hovered_boss_ = &boss;
            };
            if (boss.coords.empty()) {
                const ImVec2 base = MarkerPoint(info);
                const int slot = stacked[boss.map_id]++;
                const float step = size * 2.2f / PixelsPerUnit();
                draw(ImVec2(base.x - step * 2 + step * slot, base.y));
            }
            else {
                for (const auto& c : boss.coords) draw(ImVec2(c.x, c.y));
            }
        }
    }

    void DrawBossTooltip(const world_map_data::EliteBossLocation& boss)
    {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 26);
        ImGui::PushFont(sdk::Host().font_bold, ui::kFontSizeTitle);
        ImGui::TextUnformatted(boss.boss_name);
        ImGui::PopFont();
        ImGui::TextColored(Vec4(ui::color::TextSecondary), "%s", game_text::MapName(static_cast<uint32_t>(boss.map_id)).c_str());
        // The same boss can carry several elites (one table row each).
        for (const auto& other : world_map_data::elite_boss_locations) {
            if (other.map_id != boss.map_id || std::string_view(other.boss_name) != boss.boss_name) continue;
            const auto* skill = GW::SkillbarMgr::GetSkillConstantData(other.skill_id);
            const uint32_t prof = skill ? static_cast<uint32_t>(skill->profession) : 0;
            ImGui::TextColored(Vec4(party_window::ProfessionColor(prof)), "Elite: %s (%s)", game_text::SkillName(static_cast<uint32_t>(other.skill_id)).c_str(),
                               prof < 11 ? kProfessionShort[prof] : "?");
            if (GW::SkillbarMgr::GetIsSkillLearnt(other.skill_id)) {
                ImGui::SameLine();
                ImGui::TextColored(Vec4(ui::color::Success), "learnt");
            }
        }
        if (boss.note) ImGui::TextColored(Vec4(ui::color::Warning), "%s", boss.note);
        if (settings_.elite_wiki_details) DrawWikiDetails(boss.boss_name);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }

    void DrawWikiDetails(const std::string& name)
    {
        const auto& lookup = wiki_.Get(name);
        if (lookup.state == wiki_cache::State::Loading) {
            ImGui::Separator();
            ImGui::TextColored(Vec4(ui::color::TextSecondary), "Loading skills and drops from the wiki...");
            return;
        }
        if (lookup.state == wiki_cache::State::Failed) {
            ImGui::Separator();
            ImGui::TextColored(Vec4(ui::color::Error), "Could not load the wiki: %s", lookup.error.c_str());
            return;
        }
        const auto& page = lookup.page;
        if (page.skills_used.empty() && page.items_dropped.empty()) {
            ImGui::Separator();
            ImGui::TextColored(Vec4(ui::color::TextSecondary), "The wiki lists no skills or drops for this name.");
            return;
        }
        UpdateSkillIndex();
        const auto* me = GW::Agents::GetControlledCharacter();
        const uint32_t primary = me ? static_cast<uint32_t>(me->primary) : 0, secondary = me ? static_cast<uint32_t>(me->secondary) : 0;
        if (!page.skills_used.empty()) {
            ImGui::SeparatorText("Skills (Signet of Capture)");
            for (const auto& entry : page.skills_used) {
                const auto it = skill_ids_.find(entry.name);
                const auto* skill = it != skill_ids_.end() ? GW::SkillbarMgr::GetSkillConstantData(static_cast<GW::Constants::SkillID>(it->second)) : nullptr;
                const bool elite = skill ? skill->IsElite() : entry.detail.find("elite") != std::string::npos;
                if (!skill) {
                    ImGui::BulletText("%s%s", entry.name.c_str(), elite ? " (elite)" : "");
                    continue;
                }
                const auto prof = static_cast<uint32_t>(skill->profession);
                const bool learnt = GW::SkillbarMgr::GetIsSkillLearnt(static_cast<GW::Constants::SkillID>(it->second));
                const bool yours = prof != 0 && (prof == primary || prof == secondary);
                const bool capturable = skill->IsPlayable() && prof != 0 && prof < 11;
                const ImU32 col = !capturable ? ui::color::TextMuted : yours && !learnt ? party_window::ProfessionColor(prof) : ui::color::TextSecondary;
                ImGui::Bullet();
                ImGui::PushStyleColor(ImGuiCol_Text, col);
                if (elite) ImGui::PushFont(sdk::Host().font_bold, 0.0f);
                ImGui::TextUnformatted(entry.name.c_str());
                if (elite) ImGui::PopFont();
                ImGui::PopStyleColor();
                ImGui::SameLine();
                const std::string tag = !capturable ? "not capturable"
                                        : std::format("{}{}", kProfessionShort[prof], elite ? ", elite" : "");
                ImGui::TextColored(Vec4(ui::color::TextMuted), "(%s)", tag.c_str());
                if (learnt) {
                    ImGui::SameLine();
                    ImGui::TextColored(Vec4(ui::color::Success), "learnt");
                }
            }
            ImGui::TextColored(Vec4(ui::color::TextMuted), "Coloured: your profession and not learnt yet.");
        }
        if (!page.items_dropped.empty()) {
            ImGui::SeparatorText("Drops");
            for (const auto& entry : page.items_dropped) {
                const bool unique = entry.detail.find("unique") != std::string::npos;
                if (unique) ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0x40, 0xD0, 0x40, 0xFF));  // green items
                ImGui::BulletText("%s%s%s", entry.name.c_str(), entry.detail.empty() ? "" : " ", entry.detail.c_str());
                if (unique) ImGui::PopStyleColor();
            }
        }
    }

    // English skill name -> id, filled as the game decodes the names (a few frames after
    // the first boss tooltip). Wiki pages name skills in English.
    void UpdateSkillIndex()
    {
        if (!skill_index_started_) {
            skill_index_started_ = true;
            for (uint32_t id = 1; id <= kLastSkillId; ++id) {
                const auto* skill = GW::SkillbarMgr::GetSkillConstantData(static_cast<GW::Constants::SkillID>(id));
                if (skill && skill->name) unresolved_skills_.push_back(id);
            }
        }
        if (unresolved_skills_.empty()) return;
        std::erase_if(unresolved_skills_, [this](uint32_t id) {
            const auto& name = game_text::SkillName(id, game_text::kEnglish);
            if (name.empty()) return false;
            if (name == " ") return true;
            const auto* skill = GW::SkillbarMgr::GetSkillConstantData(static_cast<GW::Constants::SkillID>(id));
            auto [it, inserted] = skill_ids_.try_emplace(name, id);
            // Monster and PvP copies share names with the player skill; keep the player one.
            if (!inserted && skill->IsPlayable() && !skill->IsPvP()) {
                const auto* existing = GW::SkillbarMgr::GetSkillConstantData(static_cast<GW::Constants::SkillID>(it->second));
                if (!existing || !existing->IsPlayable() || existing->IsPvP()) it->second = id;
            }
            return true;
        });
    }

    wiki_cache::Cache wiki_;
    const world_map_data::EliteBossLocation* hovered_boss_ = nullptr;
    std::unordered_map<std::string, uint32_t> skill_ids_;
    std::vector<uint32_t> unresolved_skills_;
    bool skill_index_started_ = false;

    GW::MemoryPatcher outposts_patch_;
    GW::MemoryPatcher carto_patch_;
    bool initialized_ = false;
    bool revealed_ = false;
    GW::WorldMapContext* ctx_ = nullptr;
    ImVec2 min_{}, max_{};
    std::string tooltip_;
};

}

sdk::IModule* CreateWorldMap()
{
    return new WorldMap();
}

}
