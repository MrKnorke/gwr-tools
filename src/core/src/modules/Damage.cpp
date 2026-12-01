// Port of GWToolbox++ PartyDamage (MIT): damage and healing per party member, read from
// the game's damage packets and drawn as bars next to the party window. /dmg posts it.
// Extended: companions (pets, spirits, minions, summons) are tracked and credited to their owner,
// plus total healing and condition/hex removals (counted per successful cast of a removal skill
// on an ally who showed a condition/hex at cast time; GW does not report the exact removal count).
// Health degeneration on foes counts as damage and regeneration on allies as healing: GW sends no damage
// packets for pips, so when a party member's skill with a duration lands, the drop (degen) or rise (regen)
// of the target's pips is attributed to them and credited live until the effect ends -- after its
// duration at the caster's attribute rank, when it is overwritten by the same skill, when the target dies,
// or when the target's pips no longer show it (removed). One pip is 2 HP per second.
// Prevented damage: protection a party member puts on allies (Protective Spirit, Shielding Hands, armor shouts,
// Union, ...) is tracked like the pips, and every hit a protected ally takes is reconstructed backwards
// (PreventionLogic) to credit the caster with what the protection kept off. Blocks are not counted.
// Not ported: condition DPS breakdown.
#include "BuiltinModules.h"
#include "PreventionLogic.h"
#include "game/GameText.h"
#include "game/GameUtil.h"
#include "game/PartyWindow.h"

#include <gwr/TextUtil.h>
#include <gwr/sdk/Widget.h>
#include <gwr/ui/Theme.h>
#include <gwr/ui/Widgets.h>

#include <GWCA/Constants/Constants.h>
#include <GWCA/Constants/Skills.h>
#include <GWCA/Context/WorldContext.h>
#include <GWCA/GameEntities/Agent.h>
#include <GWCA/GameEntities/Attribute.h>
#include <GWCA/GameEntities/Skill.h>
#include <GWCA/Managers/AgentMgr.h>
#include <GWCA/Managers/ChatMgr.h>
#include <GWCA/Managers/EffectMgr.h>
#include <GWCA/Managers/MapMgr.h>
#include <GWCA/Managers/PartyMgr.h>
#include <GWCA/Managers/SkillbarMgr.h>
#include <GWCA/Managers/StoCMgr.h>
#include <GWCA/Packets/StoC.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <utility>

namespace gwr::core {

inline namespace damage_impl {

using Clock = std::chrono::steady_clock;
namespace V = GW::Packet::StoC::GenericValueID;

constexpr const char* kProf[] = {"", "W", "R", "Mo", "N", "Me", "E", "A", "Rt", "P", "D"};

// A companion spawned within this window after a party member's skill, and this close to them, is theirs.
constexpr auto kSpawnWindow = std::chrono::milliseconds(2500);
constexpr float kSpawnRange = 1500.0f;

// After a skill lands, its effect on the target's pips is measured for this long.
constexpr auto kPipSettle = std::chrono::milliseconds(1000);
// Slack on top of the computed effect duration (packet latency).
constexpr auto kPipSlack = std::chrono::milliseconds(500);
constexpr uint32_t kMaintained = 0x20000; // Skill::duration0 of maintained effects: no fixed duration
// Attribute rank assumed when a caster's attributes are unknown (other players, companions).
constexpr float kUnknownRank = 20.0f;
// The same for the strength of a protection: rather too little than too much.
constexpr float kUnknownValueRank = 12.0f;
// After a protection lands, its effect may take a moment to show on the target.
constexpr auto kGuardSettle = std::chrono::milliseconds(1500);

namespace P = gwr::prevention;

enum GuardFlag : uint16_t {
    kEnchantment = 1,     // ends when the target is no longer enchanted
    kWeaponSpell = 2,     // ends when the target no longer has a weapon spell
    kPartyShout = 4,      // all party members within earshot of the caster
    kNotSelf = 8,         // other ally only
    kStill = 16,          // only while the target is not moving
    kAfflicted = 32,      // only while the target is hexed or has a condition
    kAttacksOnly = 64,    // not for armor-ignoring damage
    kCasterAbove50 = 128, // ends when the caster is below 50% Health as the target takes damage
    kStacking = 256,      // the reduction grows by its value with every hit
    kSpiritArea = 512,    // binding ritual: non-spirit allies within spirit range of the spirit
};

struct GuardSpec {
    GW::Constants::SkillID skill;
    P::Kind kind;
    float v0, v15;        // strength at attribute rank 0 and 15 (GW scales linearly)
    uint16_t flags;
    uint8_t max_hits = 0; // ends after this many hits (0: no limit)
};

// PvE versions, values from the Guild Wars wiki. Mark of Protection and Spirit Bond heal, so they already count
// as healing. Blocks (Guardian, Aegis, Shield of Deflection's block, Displacement) are left out: no packet for a block is known.
constexpr GuardSpec kGuards[] = {
    {GW::Constants::SkillID::Protective_Spirit, P::Kind::Cap, 0.10f, 0.10f, kEnchantment},
    {GW::Constants::SkillID::Protective_Bond, P::Kind::Cap, 0.05f, 0.05f, kEnchantment},
    {GW::Constants::SkillID::Shielding_Hands, P::Kind::Flat, 3, 18, kEnchantment},
    {GW::Constants::SkillID::Shield_of_Absorption, P::Kind::Flat, 5, 5, kEnchantment | kStacking},
    {GW::Constants::SkillID::Life_Barrier, P::Kind::Percent, 0.20f, 0.50f, kEnchantment | kNotSelf | kCasterAbove50},
    {GW::Constants::SkillID::Shield_of_Deflection, P::Kind::Armor, 15, 30, kEnchantment},
    {GW::Constants::SkillID::Life_Bond, P::Kind::Redirect, 3, 30, kEnchantment | kNotSelf | kAttacksOnly},
    {GW::Constants::SkillID::Watch_Yourself, P::Kind::Armor, 5, 25, kPartyShout, 10},
    {GW::Constants::SkillID::Stand_Your_Ground, P::Kind::Armor, 24, 24, kPartyShout | kStill},
    {GW::Constants::SkillID::Resilient_Weapon, P::Kind::Armor, 24, 24, kWeaponSpell | kAfflicted},
    {GW::Constants::SkillID::Xinraes_Weapon, P::Kind::Cap, 0.05f, 0.05f, kWeaponSpell, 1},
    {GW::Constants::SkillID::Union, P::Kind::Flat, 15, 15, kSpiritArea},
    {GW::Constants::SkillID::Shelter, P::Kind::Cap, 0.10f, 0.10f, kSpiritArea | kAttacksOnly},
};

const GuardSpec* FindGuard(uint32_t skill)
{
    for (const auto& g : kGuards) {
        if (static_cast<uint32_t>(g.skill) == skill) return &g;
    }
    return nullptr;
}

constexpr uint32_t kCondiMask = 0x0001 | 0x0002 | 0x0008 | 0x0020 | 0x0040; // bleeding, conditioned, crippled, deep wound, poisoned
constexpr uint32_t kHexMask = 0x0400 | 0x0800;                               // degen hexed, hexed

enum Removal : uint8_t { kCondi = 1, kHex = 2, kSelf = 4 };

uint8_t RemovalKind(uint32_t skill)
{
    using S = GW::Constants::SkillID;
    switch (static_cast<S>(skill)) {
    case S::Mend_Condition:
    case S::Restore_Condition:
    case S::Mend_Ailment:
    case S::Purge_Conditions:
    case S::Draw_Conditions:
    case S::Dismiss_Condition:
    case S::Smite_Condition:
    case S::Mending_Touch:
    case S::Mend_Body_and_Soul:
    case S::Weapon_of_Remedy:
    case S::Its_Just_a_Flesh_Wound:
    case S::Foul_Feast:
    case S::Antidote_Signet:
    case S::Extinguish: return kCondi;
    case S::Plague_Signet:
    case S::Plague_Sending:
    case S::Plague_Touch: return kCondi | kSelf;
    case S::Remove_Hex:
    case S::Smite_Hex:
    case S::Convert_Hexes:
    case S::Divert_Hexes:
    case S::Holy_Veil:
    case S::Cure_Hex:
    case S::Withdraw_Hexes:
    case S::Expel_Hexes:
    case S::Inspired_Hex:
    case S::Revealed_Hex:
    case S::Shatter_Hex:
    case S::Hex_Eater_Signet:
    case S::Hex_Eater_Vortex: return kHex;
    case S::Blessed_Light:
    case S::Peace_and_Harmony:
    case S::Purge_Signet:
    case S::Signet_of_Removal: return kCondi | kHex;
    case S::Contemplation_of_Purity: return kCondi | kHex | kSelf;
    default: return 0;
    }
}

struct DamageSettings {
    uint32_t color_background = IM_COL32(0, 0, 0, 76);
    uint32_t color_damage = IM_COL32(102, 153, 230, 120);
    uint32_t color_recent = IM_COL32(102, 153, 230, 205);
    uint32_t color_healing = IM_COL32(102, 230, 102, 205);
    uint32_t color_healing_total = IM_COL32(102, 230, 102, 120);
    float width = 100.0f;
    bool bars_left = true;
    int recent_ms = 7000;
    bool hide_in_outpost = false;
    bool overlay_party_window = false;
    bool show_healing = false;    // recent healing bar
    bool show_healing_bar = true; // healing total as a green bar below the damage bar
    bool show_damage = true;
    bool show_dps = false;
    bool show_percent = true;
    bool show_healing_total = false;
    bool show_condi_removal = false;
    bool show_hex_removal = false;
    bool combine_companions = true;
    bool track_pips = true; // count degeneration as damage and regeneration as healing
    bool track_prevention = true;      // credit damage kept off allies by protection skills
    bool show_prevented = false;       // shown as P<value>
    bool prevented_as_healing = false; // add prevented damage to the healing total
    int user_offset = 0;
};

struct Entry {
    uint64_t damage = 0;
    uint64_t healing = 0;
    uint64_t degen = 0; // part of damage dealt through health degeneration
    uint64_t regen = 0; // part of healing done through health regeneration
    double prevented = 0; // damage kept off allies (estimated)
    std::map<uint32_t, double> prevented_by; // skill -> part of `prevented`
    uint32_t condi_removed = 0;
    uint32_t hex_removed = 0;
    uint32_t recent_damage = 0;
    uint32_t recent_healing = 0;
    Clock::time_point last_damage{};
    Clock::time_point last_healing{};
    uint8_t primary = 0;
    uint8_t secondary = 0;

    void Add(const Entry& o)
    {
        damage += o.damage;
        healing += o.healing;
        degen += o.degen;
        regen += o.regen;
        AddPrevented(o);
        condi_removed += o.condi_removed;
        hex_removed += o.hex_removed;
        recent_damage += o.recent_damage;
        recent_healing += o.recent_healing;
    }

    void AddPrevented(const Entry& o)
    {
        prevented += o.prevented;
        for (const auto& [skill, v] : o.prevented_by) prevented_by[skill] += v;
    }
};

// What one party window bar shows.
struct Stats {
    Entry total;          // own values, plus companions as configured
    uint64_t extra = 0;   // companion damage shown separately ("+N") when not combined
    std::vector<std::pair<uint32_t, Entry>> companions;
};

// Degeneration (on a foe) or regeneration (on an ally) a tracked caster put on a target.
struct PipEffect {
    uint32_t caster = 0;
    uint32_t skill = 0;
    float rate = 0;      // attributed health change, fractions of max health per second (> 0)
    float inherited = 0; // rate taken over from the same skill it overwrote
    float baseline = 0;  // target's pip rate when the skill landed
    Clock::time_point settle_until{};
    Clock::time_point end{};
    float carry = 0;     // HP not credited yet (below one point)
};

struct PipTarget {
    bool regen = false;
    std::vector<PipEffect> effects;
};

// A protection a tracked caster put on an ally.
struct Guard {
    uint32_t caster = 0;
    const GuardSpec* spec = nullptr;
    float value = 0; // strength at the caster's rank
    Clock::time_point start{};
    Clock::time_point end{};
    uint8_t hits = 0;
};

// A protective spirit (Union, Shelter) and the party member who made it.
struct SpiritGuard {
    uint32_t owner = 0;
    const GuardSpec* spec = nullptr;
};

class Damage final : public sdk::ModuleBase<DamageSettings> {
public:
    Damage() : ModuleBase("damage") {}

    void __cdecl Initialize() override
    {
        GW::StoC::RegisterPacketCallback<GW::Packet::StoC::GenericModifier>(
            &modifier_entry_, [this](GW::HookStatus*, GW::Packet::StoC::GenericModifier* p) { OnModifier(*p); }, 0x8000);
        GW::StoC::RegisterPacketCallback<GW::Packet::StoC::GenericValue>(
            &value_entry_, [this](GW::HookStatus*, GW::Packet::StoC::GenericValue* p) { OnValue(p->value_id, p->agent_id, p->agent_id, p->value); }, 0x8000);
        // For skill activations GW fills this packet the other way round: `target` is the caster, `caster` the victim.
        GW::StoC::RegisterPacketCallback<GW::Packet::StoC::GenericValueTarget>(
            &value_target_entry_,
            [this](GW::HookStatus*, GW::Packet::StoC::GenericValueTarget* p) {
                uint32_t caster = p->target, victim = p->caster;
                // Cross-check with the agents' current skill in case the order differs for some packet.
                const auto* a = Living(caster);
                const auto* b = Living(victim);
                if (a && b && a->skill != p->value && b->skill == p->value) std::swap(caster, victim);
                OnValue(p->Value_id, caster, victim, p->value);
            },
            0x8000);
        GW::StoC::RegisterPacketCallback<GW::Packet::StoC::MapLoaded>(&map_entry_, [this](GW::HookStatus*, GW::Packet::StoC::MapLoaded*) { Reset(); }, 0x8000);
        for (const auto* cmd : {L"dmg", L"damage"}) {
            GW::Chat::CreateCommand(&chat_entry_, cmd, [](GW::HookStatus*, const wchar_t*, int argc, const LPWSTR* argv) {
                if (s_instance) s_instance->OnCommand(argc, argv);
            });
        }
        s_instance = this;
    }

    void __cdecl Terminate() override
    {
        GW::StoC::RemoveCallbacks(&modifier_entry_);
        GW::StoC::RemoveCallbacks(&value_entry_);
        GW::StoC::RemoveCallbacks(&value_target_entry_);
        GW::StoC::RemoveCallbacks(&map_entry_);
        GW::Chat::DeleteCommand(&chat_entry_);
        s_instance = nullptr;
    }

    void __cdecl Update(float) override
    {
        auto party = game_util::PartyAgentIds(true);
        auto core = game_util::PartyAgentIds(false);
        std::scoped_lock lock(mutex_);
        party_ = std::move(party);
        core_ = std::move(core);
        const auto now = Clock::now();
        const auto recent = std::chrono::milliseconds(settings_.recent_ms);
        for (auto& [id, e] : entries_) {
            if (now - e.last_damage > recent) e.recent_damage = 0;
            if (now - e.last_healing > recent) e.recent_healing = 0;
        }
        if (GW::Map::GetInstanceType() != GW::Constants::InstanceType::Loading) {
            ScanCompanions(now);
            UpdatePips(now);
            UpdateGuards(now);
        }
    }

    void __cdecl Draw(bool* visible) override
    {
        const auto type = GW::Map::GetInstanceType();
        if (!*visible || type == GW::Constants::InstanceType::Loading) return;
        if (settings_.hide_in_outpost && type == GW::Constants::InstanceType::Outpost) return;
        const auto& layout = party_window::Get();
        if (!layout) return;

        std::scoped_lock lock(mutex_);
        std::set<uint32_t> bar_ids;
        for (const auto& bar : layout->bars) bar_ids.insert(bar.agent_id);
        std::vector<Stats> stats;
        stats.reserve(layout->bars.size());
        uint64_t max = 0, max_recent = 0, max_heal = 0, max_heal_total = 0;
        for (const auto& bar : layout->bars) {
            stats.push_back(Collect(bar.agent_id, bar_ids));
            const auto& t = stats.back().total;
            max = std::max(max, t.damage + stats.back().extra);
            max_recent = std::max<uint64_t>(max_recent, t.recent_damage);
            max_heal = std::max<uint64_t>(max_heal, t.recent_healing);
            max_heal_total = std::max(max_heal_total, Healing(t));
        }
        // Split each row into damage (top) and healing (bottom) once anyone has healed.
        const bool split = settings_.show_healing_bar && max_heal_total > 0;

        // Widen the meter when a bar's text no longer fits. It only grows (no flicker as numbers change) and
        // returns to the configured width on map change, reset or a settings change.
        const float combat_s = CombatSeconds();
        std::vector<std::string> texts;
        texts.reserve(stats.size());
        float text_w = 0;
        for (const auto& s : stats) {
            texts.push_back(BarText(s, combat_s));
            if (!texts.back().empty()) text_w = std::max(text_w, ImGui::CalcTextSize(texts.back().c_str()).x);
        }
        fit_width_ = std::max(fit_width_, std::ceil(text_w + 8.0f));
        const float width = std::max(settings_.width * sdk::Scale(), fit_width_);
        const float offset = static_cast<float>(std::abs(settings_.user_offset));
        float x;
        if (settings_.overlay_party_window) {
            x = settings_.user_offset < 0 ? layout->area_max.x - offset - width : layout->area_min.x + offset;
        }
        else {
            x = layout->area_min.x - offset - width;
            if (x < 0 || settings_.user_offset < 0) x = layout->area_max.x + offset;
        }

        ImGui::SetNextWindowPos(ImVec2(x, layout->area_min.y));
        ImGui::SetNextWindowSize(ImVec2(width, layout->area_max.y - layout->area_min.y));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(4, 4));
        // Click-through unless Ctrl is held (Ctrl+click posts a bar, Ctrl+hover shows details): with "overlay
        // party window" the meter covers GW's health bars, which must stay clickable for targeting.
        const bool ctrl = ImGui::GetIO().KeyCtrl;
        ImGui::Begin("##gwr_damage", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | (ctrl ? 0 : ImGuiWindowFlags_NoInputs));
        ImGui::PopStyleVar(3);
        auto* draw = ImGui::GetWindowDrawList();
        auto frac = [](uint64_t v, uint64_t m) { return m ? static_cast<float>(v) / static_cast<float>(m) : 0.0f; };
        for (size_t i = 0; i < layout->bars.size(); ++i) {
            const auto& bar = layout->bars[i];
            const auto& s = stats[i];
            const auto& e = s.total;
            const ImVec2 a(x, bar.min.y), b(x + width, bar.max.y);
            draw->AddRectFilled(a, b, settings_.color_background);
            if (!entries_.contains(bar.agent_id) && s.companions.empty() && !s.extra) continue;
            if (split) {
                const float mid = std::round((a.y + b.y) / 2);
                const float strip = std::max(1.0f, std::round((mid - a.y) / 3));
                Bar(draw, a, ImVec2(b.x, mid), frac(e.damage + s.extra, max), settings_.color_damage);
                if (e.recent_damage) Bar(draw, ImVec2(a.x, mid - strip), ImVec2(b.x, mid), frac(e.recent_damage, max_recent), settings_.color_recent);
                Bar(draw, ImVec2(a.x, mid), b, frac(Healing(e), max_heal_total), settings_.color_healing_total);
                if (settings_.show_healing && e.recent_healing) Bar(draw, ImVec2(a.x, b.y - strip), b, frac(e.recent_healing, max_heal), settings_.color_healing);
            }
            else {
                Bar(draw, a, b, frac(e.damage + s.extra, max), settings_.color_damage);
                if (e.recent_damage) Bar(draw, ImVec2(a.x, b.y - 6), b, frac(e.recent_damage, max_recent), settings_.color_recent);
                if (settings_.show_healing && e.recent_healing) Bar(draw, a, ImVec2(b.x, a.y + 6), frac(e.recent_healing, max_heal), settings_.color_healing);
            }
            const std::string& text = texts[i];
            if (!text.empty()) {
                const ImVec2 ts = ImGui::CalcTextSize(text.c_str());
                const float tx = settings_.bars_left ? b.x - ts.x - 3 : a.x + 3;
                draw->AddText(ImVec2(tx + 1, (a.y + b.y - ts.y) / 2 + 1), IM_COL32(0, 0, 0, 200), text.c_str());
                draw->AddText(ImVec2(tx, (a.y + b.y - ts.y) / 2), ui::color::Text, text.c_str());
            }
            if (ctrl && ImGui::IsMouseHoveringRect(a, b)) {
                Tooltip(bar.agent_id, s, combat_s);
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) post_request_ = bar.agent_id;
            }
        }
        ImGui::End();
        if (post_request_) {
            const uint32_t id = std::exchange(post_request_, 0);
            PostOneLocked(id);
        }
    }

    void __cdecl DrawSettings() override
    {
        auto& s = settings_;
        bool c = false;
        ImGui::SeparatorText("Shown values");
        c |= ImGui::Checkbox("Damage total", &s.show_damage);
        ImGui::SameLine();
        c |= ImGui::Checkbox("DPS", &s.show_dps);
        ImGui::SameLine();
        c |= ImGui::Checkbox("Damage %", &s.show_percent);
        c |= ui::CheckboxHelp("Healing total", &s.show_healing_total, "Shown as H<value>.");
        ImGui::SameLine();
        c |= ui::CheckboxHelp("Condition removals", &s.show_condi_removal, "Shown as C<count>. Counts successful casts of condition removal skills on a conditioned ally.");
        ImGui::SameLine();
        c |= ui::CheckboxHelp("Hex removals", &s.show_hex_removal, "Shown as X<count>. Counts successful casts of hex removal skills on a hexed ally.");
        c |= ui::CheckboxHelp("Add companions to their owner", &s.combine_companions,
                              "Pets, spirits, minions and summons count for the party member who brought them.\n"
                              "On: the owner's bar shows owner + companions (damage, DPS, healing, removals).\n"
                              "Off: the owner's bar shows only their own damage; companions without their own bar appear as (+N).\n"
                              "Companions with their own party window bar (e.g. pets) always show their own values there.");
        c |= ui::CheckboxHelp("Count degeneration and regeneration", &s.track_pips,
                              "Health degeneration a party member puts on a foe counts as their damage, regeneration on an ally as their healing.\n"
                              "Measured from the target's pips when the skill lands and credited until the effect ends: after its duration\n"
                              "(at the caster's attribute rank), when the same skill overwrites it, when the target dies or when it is removed.\n"
                              "One pip is 2 HP per second.");
        c |= ui::CheckboxHelp("Count prevented damage", &s.track_prevention,
                              "Damage a party member's protection keeps off allies counts for them:\n"
                              "Protective Spirit, Protective Bond, Shielding Hands, Shield of Absorption, Life Barrier, Life Bond,\n"
                              "Shield of Deflection (armor), \"Watch Yourself!\", \"Stand Your Ground!\", Resilient Weapon, Xinrae's Weapon,\n"
                              "Union and Shelter.\n"
                              "GW reports only the damage left after the reduction, so the prevented part is reconstructed: exactly for\n"
                              "fixed reductions, from the armor formula for armor, and from the attacker's usual hits when a cap\n"
                              "(Protective Spirit, Shelter, ...) limited the hit. Estimated, not exact. Blocks are not counted.");
        ImGui::SameLine();
        c |= ui::CheckboxHelp("Show as P<value>", &s.show_prevented, "Prevented damage on the bar and in /dmg.");
        ImGui::SameLine();
        c |= ui::CheckboxHelp("Add to healing", &s.prevented_as_healing, "The healing total (H, tooltip, /dmg) includes prevented damage.");
        ImGui::SeparatorText("Layout");
        c |= ImGui::Checkbox("Hide in outposts", &s.hide_in_outpost);
        c |= ui::CheckboxHelp("On top of the health bars", &s.overlay_party_window, "Off: next to the party window. On: over the health bars.");
        c |= ImGui::DragInt("Offset from party window", &s.user_offset);
        c |= ImGui::SliderFloat("Width", &s.width, 40.0f, 300.0f, "%.0f px");
        c |= ImGui::Checkbox("Bars grow to the left", &s.bars_left);
        c |= ui::CheckboxHelp("Healing bar", &s.show_healing_bar,
                              "Healing total as a green bar: each row shows damage in its upper half and healing in its lower half\n"
                              "(scaled to the party's best healer). Includes prevented damage with \"Add to healing\".");
        ImGui::SameLine();
        c |= ImGui::Checkbox("Show recent healing bar", &s.show_healing);
        c |= ImGui::SliderInt("Recent bar timeout (ms)", &s.recent_ms, 1000, 10000);
        c |= ui::ColorEdit("Background", &s.color_background);
        ImGui::SameLine();
        c |= ui::ColorEdit("Damage", &s.color_damage);
        ImGui::SameLine();
        c |= ui::ColorEdit("Recent", &s.color_recent);
        ImGui::SameLine();
        c |= ui::ColorEdit("Healing", &s.color_healing_total);
        ImGui::SameLine();
        c |= ui::ColorEdit("Recent healing", &s.color_healing);
        if (ImGui::Button("Reset now")) Reset();
        ImGui::TextDisabled("/dmg posts the party ranking, /dmg me yours, /dmg reset clears it.\nCtrl+hover a bar shows details, Ctrl+click posts that member.");
        if (c) {
            fit_width_ = 0;
            RequestSave();
        }
    }

private:
    static inline Damage* s_instance = nullptr;

    static void Bar(ImDrawList* d, ImVec2 a, ImVec2 b, float fraction, ImU32 color)
    {
        const float w = (b.x - a.x) * std::clamp(fraction, 0.0f, 1.0f);
        if (w <= 0) return;
        if (s_instance && s_instance->settings_.bars_left) d->AddRectFilled(ImVec2(b.x - w, a.y), b, color);
        else d->AddRectFilled(a, ImVec2(a.x + w, b.y), color);
    }

    static std::string Short(uint64_t v)
    {
        if (v >= 10'000) return std::format("{:.1f}k", v / 1000.0);
        return std::to_string(v);
    }

    static const GW::AgentLiving* Living(uint32_t id)
    {
        const auto* a = GW::Agents::GetAgentByID(id);
        return a ? a->GetAsAgentLiving() : nullptr;
    }

    // --- companions ---------------------------------------------------------------------------

    bool Tracked(uint32_t id) const { return std::ranges::find(party_, id) != party_.end() || owner_.contains(id); }

    void ScanCompanions(Clock::time_point now)
    {
        if (const auto* world = GW::GetWorldContext(); world && world->pets.valid()) {
            for (const auto& pet : world->pets) {
                if (pet.agent_id && std::ranges::find(core_, pet.owner_agent_id) != core_.end()) owner_[pet.agent_id] = pet.owner_agent_id;
            }
        }
        const auto* agents = GW::Agents::GetAgentArray();
        if (!agents) return;
        std::set<uint32_t> present;
        for (const GW::Agent* a : *agents) {
            const auto* l = a ? a->GetAsAgentLiving() : nullptr;
            if (!l || l->IsPlayer()) continue;
            using A = GW::Constants::Allegiance;
            const bool other = std::ranges::find(party_, l->agent_id) != party_.end() && std::ranges::find(core_, l->agent_id) == core_.end();
            if (l->allegiance != A::Spirit_Pet && l->allegiance != A::Minion && !other) continue;
            present.insert(l->agent_id);
            if (!seen_.insert(l->agent_id).second || initial_scan_) continue;
            if (owner_.contains(l->agent_id)) continue;
            // New companion: credit the party member who just used a skill next to it.
            uint32_t best = 0;
            Clock::time_point best_time{};
            for (const auto id : core_) {
                const auto it = last_cast_.find(id);
                if (it == last_cast_.end() || now - it->second > kSpawnWindow || it->second <= best_time) continue;
                const auto* o = Living(id);
                if (!o || std::hypot(o->pos.x - l->pos.x, o->pos.y - l->pos.y) > kSpawnRange) continue;
                best = id;
                best_time = it->second;
            }
            if (!best) continue;
            owner_[l->agent_id] = best;
            // A protective spirit: Union or Shelter, if that is what its owner just cast (or is finishing).
            if (l->allegiance == A::Spirit_Pet) {
                uint32_t skill = 0;
                if (const auto ls = last_skill_.find(best); ls != last_skill_.end() && now - ls->second.second <= kSpawnWindow) skill = ls->second.first;
                if (const auto* spec = FindGuard(skill); !spec || !(spec->flags & kSpiritArea)) {
                    if (const auto c = casting_.find(best); c != casting_.end()) skill = c->second.first;
                }
                if (const auto* spec = FindGuard(skill); spec && (spec->flags & kSpiritArea)) spirit_guards_[l->agent_id] = {best, spec};
            }
        }
        initial_scan_ = false;
        // Companions that vanished (died and decayed): keep their numbers with the owner, free the id for reuse.
        for (auto it = seen_.begin(); it != seen_.end();) {
            if (present.contains(*it)) {
                ++it;
                continue;
            }
            if (const auto o = owner_.find(*it); o != owner_.end()) {
                if (const auto e = entries_.find(*it); e != entries_.end()) {
                    retired_[o->second].Add(e->second);
                    entries_.erase(e);
                }
                owner_.erase(o);
            }
            it = seen_.erase(it);
        }
    }

    Stats Collect(uint32_t agent_id, const std::set<uint32_t>& bar_ids) const
    {
        Stats s;
        if (const auto it = entries_.find(agent_id); it != entries_.end()) s.total = it->second;
        auto add = [&](const Entry& e, bool own_bar) {
            if (settings_.combine_companions) {
                s.total.Add(e);
                return;
            }
            if (own_bar) return;
            s.extra += e.damage;
            s.total.healing += e.healing;
            s.total.regen += e.regen;
            s.total.AddPrevented(e);
            s.total.condi_removed += e.condi_removed;
            s.total.hex_removed += e.hex_removed;
        };
        for (const auto& [id, owner] : owner_) {
            if (owner != agent_id) continue;
            const auto it = entries_.find(id);
            if (it == entries_.end()) continue;
            s.companions.emplace_back(id, it->second);
            add(it->second, bar_ids.contains(id));
        }
        if (const auto it = retired_.find(agent_id); it != retired_.end()) {
            s.companions.emplace_back(0, it->second);
            add(it->second, false);
        }
        return s;
    }

    // --- text -----------------------------------------------------------------------------------

    std::string BarText(const Stats& s, float combat_s) const
    {
        const auto& e = s.total;
        std::string t;
        auto part = [&](const std::string& p) {
            if (!t.empty()) t += ' ';
            t += p;
        };
        if (settings_.show_damage) part(s.extra ? std::format("{}(+{})", Short(e.damage), Short(s.extra)) : Short(e.damage));
        if (settings_.show_dps && combat_s > 0) part(std::format("{:.0f}/s", e.damage / combat_s));
        if (settings_.show_percent && total_) part(std::format("{:.0f}%", 100.0 * e.damage / total_));
        if (settings_.show_healing_total && Healing(e)) part("H" + Short(Healing(e)));
        if (settings_.show_prevented && Prevented(e)) part("P" + Short(Prevented(e)));
        if (settings_.show_condi_removal && e.condi_removed) part(std::format("C{}", e.condi_removed));
        if (settings_.show_hex_removal && e.hex_removed) part(std::format("X{}", e.hex_removed));
        return t;
    }

    static uint64_t Prevented(const Entry& e) { return static_cast<uint64_t>(std::llround(e.prevented)); }

    // Healing as shown: with "add to healing", prevented damage counts too.
    uint64_t Healing(const Entry& e) const { return e.healing + (settings_.prevented_as_healing ? Prevented(e) : 0); }

    static std::string NameOf(uint32_t id)
    {
        if (!id) return "Departed companions";
        const auto& n = game_text::AgentName(id);
        return n.empty() ? std::to_string(id) : n;
    }

    void Tooltip(uint32_t agent_id, const Stats& s, float combat_s) const
    {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted(NameOf(agent_id).c_str());
        ImGui::Separator();
        const auto& e = s.total;
        const float dps = combat_s > 0 ? e.damage / combat_s : 0.0f;
        ImGui::Text("Damage: %llu (%.0f/s)%s", static_cast<unsigned long long>(e.damage), dps, settings_.combine_companions && !s.companions.empty() ? " incl. companions" : "");
        if (s.extra) ImGui::Text("Companion damage: %llu (%.0f/s)", static_cast<unsigned long long>(s.extra), combat_s > 0 ? s.extra / combat_s : 0.0f);
        ImGui::Text("Healing: %llu%s", static_cast<unsigned long long>(Healing(e)), settings_.prevented_as_healing && Prevented(e) ? " incl. prevented" : "");
        if (e.degen || e.regen) {
            ImGui::Text("Through degeneration: %llu dmg   regeneration: %llu heal", static_cast<unsigned long long>(e.degen), static_cast<unsigned long long>(e.regen));
        }
        if (Prevented(e)) {
            ImGui::Text("Prevented damage (estimated): %llu", static_cast<unsigned long long>(Prevented(e)));
            std::vector<std::pair<uint32_t, double>> by(e.prevented_by.begin(), e.prevented_by.end());
            std::ranges::sort(by, [](const auto& a, const auto& b) { return a.second > b.second; });
            for (const auto& [skill, v] : by) {
                if (v < 0.5) continue;
                const auto& name = game_text::SkillName(skill);
                ImGui::Text("   %s: %lld", name.empty() ? std::to_string(skill).c_str() : name.c_str(), std::llround(v));
            }
        }
        ImGui::Text("Condition removals: %u   Hex removals: %u", e.condi_removed, e.hex_removed);
        ImGui::Text("Combat time: %.0f s", combat_s);
        if (!s.companions.empty()) {
            ImGui::Separator();
            for (const auto& [id, c] : s.companions) {
                ImGui::Text("%s: %llu dmg, %llu heal", NameOf(id).c_str(), static_cast<unsigned long long>(c.damage), static_cast<unsigned long long>(c.healing));
            }
        }
        ImGui::EndTooltip();
    }

    // --- packets --------------------------------------------------------------------------------

    void OnModifier(const GW::Packet::StoC::GenericModifier& p)
    {
        if (p.type != V::damage && p.type != V::critical && p.type != V::armorignoring) return;
        if (p.value == 0) return;
        const bool heal = p.value > 0;
        const auto* cause = Living(p.cause_id);
        if (!cause) return;
        if (cause->allegiance == GW::Constants::Allegiance::Enemy) {
            if (const auto* target = heal ? nullptr : Living(p.target_id)) {
                std::scoped_lock lock(mutex_);
                OnAllyHit(p, *target);
            }
            return;
        }
        const auto* target = Living(p.target_id);
        if (!target) return;
        const auto al = target->allegiance;
        const bool friendly = al == GW::Constants::Allegiance::Ally_NonAttackable || al == GW::Constants::Allegiance::Spirit_Pet ||
                              al == GW::Constants::Allegiance::Minion;
        if (!heal && (target->login_number != 0 || friendly)) return;
        if (heal && !friendly) return;

        std::scoped_lock lock(mutex_);
        if (!Tracked(p.cause_id)) return;
        const float magnitude = std::min(heal ? 1.0f - target->hp : target->hp, std::fabs(p.value));
        const long amount = std::lround(magnitude * MaxHp(*target));

        auto& e = Touch(p.cause_id, cause);
        const auto now = Clock::now();
        const auto value = static_cast<uint32_t>(std::max(0L, amount));
        if (heal) CreditHealing(e, value, now);
        else CreditDamage(e, value, now);
    }

    // Max health of an agent: exact for the own character, else the last seen value for its kind or an estimate from its level.
    float MaxHp(const GW::AgentLiving& t)
    {
        auto& hp_map = GW::PartyMgr::GetIsPartyInHardMode() ? hp_hm_ : hp_nm_;
        if (t.max_hp > 0 && t.max_hp < 100000) {
            hp_map[t.player_number] = t.max_hp;
            return static_cast<float>(t.max_hp);
        }
        if (const auto it = hp_map.find(t.player_number); it != hp_map.end()) return static_cast<float>(it->second);
        return static_cast<float>(t.level * 20 + 100);
    }

    void CreditHealing(Entry& e, uint32_t value, Clock::time_point now)
    {
        e.healing += value;
        e.recent_healing += value;
        e.last_healing = now;
    }

    void CreditDamage(Entry& e, uint32_t value, Clock::time_point now)
    {
        e.damage += value;
        e.recent_damage += value;
        e.last_damage = now;
        total_ += value;
        if (!fight_start_) {
            fight_start_ = now;
        }
        else if (now - last_hit_ > std::chrono::seconds(5)) {
            combat_ += last_hit_ - *fight_start_;
            fight_start_ = now;
        }
        last_hit_ = now;
    }

    // --- degeneration / regeneration --------------------------------------------------------------

    // Net health regeneration of an agent in fractions of max health per second (negative: degeneration).
    static float PipRate(const GW::AgentLiving& v, float max_hp)
    {
        // hp_pips holds that fraction; values beyond any real fraction would be whole pips (2 HP/s each).
        return std::fabs(v.hp_pips) > 1.0f ? v.hp_pips * 2.0f / max_hp : v.hp_pips;
    }

    // The caster's rank in the skill's attribute, when known.
    static std::optional<float> KnownRank(uint32_t caster, const GW::Skill& data)
    {
        const auto attribute = static_cast<size_t>(data.attribute);
        if (const auto* attrs = GW::PartyMgr::GetAgentAttributes(caster); attrs && attribute < 54) return static_cast<float>(attrs[attribute].level);
        return std::nullopt;
    }

    // When an effect of `data` cast now by `caster` runs out (never for maintained enchantments).
    static Clock::time_point EffectEnd(uint32_t caster, const GW::Skill& data, Clock::time_point now)
    {
        if (data.duration0 == kMaintained) return Clock::time_point::max();
        const float rank = KnownRank(caster, data).value_or(kUnknownRank);
        const float d0 = static_cast<float>(data.duration0), d15 = static_cast<float>(data.duration15);
        const float seconds = std::max(0.0f, d0 + (d15 - d0) * rank / 15.0f);
        return now + std::chrono::milliseconds(std::lround(seconds * 1000.0f)) + kPipSlack;
    }

    // A skill of `caster` landed on `victim` (instant skill, or a cast that finished).
    void Land(uint32_t caster, uint32_t skill, uint32_t victim, Clock::time_point now)
    {
        last_skill_[caster] = {skill, now};
        LandPips(caster, skill, victim, now);
        LandGuard(caster, skill, victim, now);
    }

    // A skill of `caster` landed on `victim`: if it has a duration, start measuring what it does to the victim's pips.
    void LandPips(uint32_t caster, uint32_t skill, uint32_t victim, Clock::time_point now)
    {
        if (!settings_.track_pips || !skill || !Tracked(caster)) return;
        const auto* data = GW::SkillbarMgr::GetSkillConstantData(static_cast<GW::Constants::SkillID>(skill));
        if (!data || (data->duration0 == 0 && data->duration15 == 0)) return;
        const auto* v = Living(victim);
        if (!v || v->GetIsDead()) return;
        using A = GW::Constants::Allegiance;
        const bool regen = victim == caster || v->allegiance == A::Ally_NonAttackable || v->allegiance == A::Spirit_Pet || v->allegiance == A::Minion;
        if (!regen && (v->allegiance != A::Enemy || v->login_number != 0)) return;

        const auto end = EffectEnd(caster, *data, now);

        auto& target = pip_targets_[victim];
        if (target.effects.empty()) target.regen = regen;
        if (target.regen != regen) return;
        // The same skill again replaces the running one: that one stops here (credited so far), the new one
        // takes over its pips plus whatever more it brings.
        float inherited = 0;
        std::erase_if(target.effects, [&](const PipEffect& e) {
            if (e.skill != skill) return false;
            inherited = e.rate;
            return true;
        });
        PipEffect e;
        e.caster = caster;
        e.skill = skill;
        e.rate = e.inherited = inherited;
        e.baseline = PipRate(*v, MaxHp(*v));
        e.settle_until = now + kPipSettle;
        e.end = end;
        target.effects.push_back(e);
    }

    void UpdatePips(Clock::time_point now)
    {
        const float dt = last_pip_update_ == Clock::time_point{} ? 0.0f : std::min(0.5f, std::chrono::duration<float>(now - last_pip_update_).count());
        last_pip_update_ = now;
        if (!settings_.track_pips) {
            pip_targets_.clear();
            return;
        }
        for (auto it = pip_targets_.begin(); it != pip_targets_.end();) {
            const auto* v = Living(it->first);
            if (!v || v->GetIsDead() || v->hp <= 0.0f) it->second.effects.clear();
            else UpdatePipTarget(*v, it->second, now, dt);
            it = it->second.effects.empty() ? pip_targets_.erase(it) : std::next(it);
        }
    }

    void UpdatePipTarget(const GW::AgentLiving& v, PipTarget& target, Clock::time_point now, float dt)
    {
        const float max_hp = MaxHp(v);
        const float pip = 2.0f / max_hp; // one pip in fractions of max health per second
        const float rate = PipRate(v, max_hp);
        const float actual = std::max(0.0f, target.regen ? rate : -rate);
        auto& effects = target.effects;
        std::erase_if(effects, [&](PipEffect& e) {
            if (!Tracked(e.caster) || now >= e.end) return true;
            if (now < e.settle_until) {
                e.rate = std::max(e.rate, e.inherited + (target.regen ? rate - e.baseline : e.baseline - rate));
                return false;
            }
            return e.rate < pip / 2; // the skill changed nothing on the pips
        });

        float attributed = 0;
        for (const auto& e : effects) attributed += e.rate;
        // The target shows less than is attributed: an effect was removed. Drop the one matching the gap.
        if (const float excess = attributed - actual; excess > pip / 2) {
            auto best = effects.end();
            float best_diff = pip / 2;
            for (auto e = effects.begin(); e != effects.end(); ++e) {
                if (now < e->settle_until) continue;
                if (const float diff = std::fabs(e->rate - excess); diff <= best_diff) {
                    best = e;
                    best_diff = diff;
                }
            }
            if (best != effects.end()) {
                attributed -= best->rate;
                effects.erase(best);
            }
        }

        if (dt <= 0.0f || attributed <= 0.0f || (target.regen && v.hp >= 0.999f)) return;
        // Never credit more than the target actually loses (or gains), e.g. when its own regeneration offsets the degen.
        const float scale = std::min(1.0f, actual / attributed);
        for (auto& e : effects) {
            e.carry += e.rate * scale * dt * max_hp;
            const auto whole = static_cast<uint32_t>(e.carry);
            if (!whole) continue;
            e.carry -= static_cast<float>(whole);
            auto& entry = Touch(e.caster, Living(e.caster));
            if (target.regen) {
                entry.regen += whole;
                CreditHealing(entry, whole, now);
            }
            else {
                entry.degen += whole;
                CreditDamage(entry, whole, now);
            }
        }
    }

    // --- prevented damage --------------------------------------------------------------------------

    static float Distance(const GW::AgentLiving& a, const GW::AgentLiving& b) { return std::hypot(a.pos.x - b.pos.x, a.pos.y - b.pos.y); }

    bool InParty(uint32_t id) const { return std::ranges::find(party_, id) != party_.end(); }

    // A tracked caster's protection skill landed: put it on the ally (or, for a shout, the party in earshot).
    void LandGuard(uint32_t caster, uint32_t skill, uint32_t victim, Clock::time_point now)
    {
        if (!settings_.track_prevention || !Tracked(caster)) return;
        const auto* spec = FindGuard(skill);
        if (!spec || (spec->flags & kSpiritArea)) return; // spirits: ScanCompanions picks them up when they appear
        const auto* data = GW::SkillbarMgr::GetSkillConstantData(spec->skill);
        if (!data) return;
        const float rank = KnownRank(caster, *data).value_or(kUnknownValueRank);
        Guard g;
        g.caster = caster;
        g.spec = spec;
        g.value = spec->v0 + (spec->v15 - spec->v0) * rank / 15.0f;
        g.start = now;
        g.end = EffectEnd(caster, *data, now);
        // One instance per target: a recast (by anyone) replaces the running one.
        auto put = [&](uint32_t target) {
            auto& list = guards_[target];
            std::erase_if(list, [&](const Guard& o) { return o.spec == spec; });
            list.push_back(g);
        };
        if (spec->flags & kPartyShout) {
            const auto* c = Living(caster);
            if (!c) return;
            for (const auto id : party_) {
                const auto* t = Living(id);
                if (t && t->GetIsAlive() && Distance(*c, *t) <= GW::Constants::Range::Earshot) put(id);
            }
            return;
        }
        if ((spec->flags & kNotSelf) && victim == caster) return;
        if (InParty(victim)) put(victim);
    }

    // Whether a protection is still on its target.
    bool StillActive(const Guard& g, const GW::AgentLiving& t, Clock::time_point now) const
    {
        if (now >= g.end || !Tracked(g.caster)) return false;
        if (now - g.start < kGuardSettle) return true;
        if ((g.spec->flags & kEnchantment) && !t.GetIsEnchanted()) return false;
        if ((g.spec->flags & kWeaponSpell) && !t.GetIsWeaponSpelled()) return false;
        // Own character and heroes: their effect list says exactly whether it is still there.
        if (const auto* effects = GW::Effects::GetAgentEffects(t.agent_id); effects && effects->valid()) {
            return std::ranges::any_of(*effects, [&](const GW::Effect& e) { return e.skill_id == g.spec->skill; });
        }
        return true;
    }

    void UpdateGuards(Clock::time_point now)
    {
        if (!settings_.track_prevention) {
            guards_.clear();
            spirit_guards_.clear();
            return;
        }
        for (auto it = guards_.begin(); it != guards_.end();) {
            const auto* t = Living(it->first);
            if (!t || !t->GetIsAlive()) it->second.clear();
            else std::erase_if(it->second, [&](const Guard& g) { return !StillActive(g, *t, now); });
            it = it->second.empty() ? guards_.erase(it) : std::next(it);
        }
        std::erase_if(spirit_guards_, [&](const auto& kv) {
            const auto* s = Living(kv.first);
            return !s || !s->GetIsAlive() || !Tracked(kv.second.owner);
        });
    }

    // A foe hit a party member: credit what the protections on them kept off.
    void OnAllyHit(const GW::Packet::StoC::GenericModifier& p, const GW::AgentLiving& target)
    {
        if (!settings_.track_prevention || !InParty(p.target_id) || !target.GetIsAlive()) return;
        const auto now = Clock::now();
        const bool armor_ignoring = p.type == V::armorignoring;
        std::vector<P::Layer> layers;
        std::vector<std::pair<uint32_t, uint32_t>> credit; // caster, skill per layer
        std::vector<Guard*> used;

        auto guards = guards_.find(p.target_id);
        if (guards != guards_.end()) {
            auto& list = guards->second;
            std::erase_if(list, [&](const Guard& g) {
                if (!(g.spec->flags & kCasterAbove50)) return false;
                const auto* c = Living(g.caster);
                return !c || c->hp < 0.5f;
            });
            for (auto& g : list) {
                const auto f = g.spec->flags;
                if (now >= g.end) continue;
                if (armor_ignoring && ((f & kAttacksOnly) || g.spec->kind == P::Kind::Armor)) continue;
                if ((f & kStill) && target.GetIsMoving()) continue;
                if ((f & kAfflicted) && !(target.effects & (kCondiMask | kHexMask))) continue;
                const float value = (f & kStacking) ? g.value * static_cast<float>(g.hits + 1) : g.value;
                layers.push_back({g.spec->kind, value});
                credit.emplace_back(g.caster, static_cast<uint32_t>(g.spec->skill));
                used.push_back(&g);
            }
        }
        for (const auto& [spirit, sg] : spirit_guards_) {
            if (armor_ignoring && (sg.spec->flags & kAttacksOnly)) continue;
            const auto* s = Living(spirit);
            if (!s || !s->GetIsAlive() || Distance(*s, target) > GW::Constants::Range::Spirit) continue;
            layers.push_back({sg.spec->kind, sg.spec->v0});
            credit.emplace_back(sg.owner, static_cast<uint32_t>(sg.spec->skill));
        }

        const float max_hp = MaxHp(target);
        const float observed = std::fabs(p.value) * max_hp;
        // The attacker's usual damage, kept apart for armor-ignoring hits: stands in for hits a cap hid.
        const uint64_t key = (static_cast<uint64_t>(p.cause_id) << 1) | (armor_ignoring ? 1 : 0);
        std::optional<float> estimate;
        if (const auto it = raw_estimate_.find(key); it != raw_estimate_.end()) estimate = it->second;
        const auto r = P::Unmitigate(observed, max_hp, !armor_ignoring, layers, estimate);
        if (!r.capped) {
            auto& e = raw_estimate_[key];
            e = e > 0 ? e * 0.7f + r.raw * 0.3f : r.raw;
        }

        for (size_t i = 0; i < layers.size(); ++i) {
            if (r.prevented[i] <= 0) continue;
            auto& e = Touch(credit[i].first, Living(credit[i].first));
            e.prevented += r.prevented[i];
            e.prevented_by[credit[i].second] += r.prevented[i];
        }
        if (guards != guards_.end()) {
            for (auto* g : used) ++g->hits;
            std::erase_if(guards->second, [](const Guard& g) { return g.spec->max_hits && g.hits >= g.spec->max_hits; });
        }
    }

    Entry& Touch(uint32_t id, const GW::AgentLiving* l)
    {
        auto& e = entries_[id];
        if (l) {
            e.primary = static_cast<uint8_t>(l->primary);
            e.secondary = static_cast<uint8_t>(l->secondary);
        }
        return e;
    }

    void OnValue(uint32_t value_id, uint32_t caster, uint32_t victim, uint32_t value)
    {
        switch (value_id) {
        case V::skill_activated:
        case V::instant_skill_activated:
        case V::attack_skill_activated:
        case V::skill_finished:
        case V::attack_skill_finished:
        case V::skill_stopped:
        case V::attack_skill_stopped:
        case V::interrupted: break;
        default: return;
        }
        std::scoped_lock lock(mutex_);
        const auto now = Clock::now();
        switch (value_id) {
        case V::skill_activated:
        case V::instant_skill_activated:
        case V::attack_skill_activated: {
            last_cast_[caster] = now;
            if (value_id == V::instant_skill_activated) Land(caster, value, victim, now);
            else casting_[caster] = {value, victim};
            const uint8_t kind = RemovalKind(value);
            if (!kind) pending_.erase(caster);
            if (!kind || !Tracked(caster)) return;
            const auto* who = Living((kind & kSelf) ? caster : victim);
            if (!who) return;
            uint8_t flags = 0;
            if ((kind & kCondi) && (who->effects & kCondiMask)) flags |= kCondi;
            if ((kind & kHex) && (who->effects & kHexMask)) flags |= kHex;
            if (!flags) return;
            if (value_id == V::instant_skill_activated) Credit(caster, flags);
            else pending_[caster] = flags;
            return;
        }
        case V::skill_finished:
        case V::attack_skill_finished:
            last_cast_[caster] = now;
            if (const auto it = casting_.find(caster); it != casting_.end()) {
                Land(caster, it->second.first, it->second.second, now);
                casting_.erase(it);
            }
            if (const auto it = pending_.find(caster); it != pending_.end()) {
                Credit(caster, it->second);
                pending_.erase(it);
            }
            return;
        default:
            pending_.erase(caster);
            casting_.erase(caster);
            return;
        }
    }

    void Credit(uint32_t caster, uint8_t flags)
    {
        auto& e = Touch(caster, Living(caster));
        if (flags & kCondi) ++e.condi_removed;
        if (flags & kHex) ++e.hex_removed;
    }

    float CombatSeconds() const
    {
        auto t = combat_;
        if (fight_start_) t += last_hit_ - *fight_start_;
        return std::chrono::duration<float>(t).count();
    }

    void Reset()
    {
        std::scoped_lock lock(mutex_);
        entries_.clear();
        retired_.clear();
        owner_.clear();
        seen_.clear();
        pending_.clear();
        casting_.clear();
        pip_targets_.clear();
        last_pip_update_ = {};
        guards_.clear();
        spirit_guards_.clear();
        raw_estimate_.clear();
        last_skill_.clear();
        last_cast_.clear();
        initial_scan_ = true;
        total_ = 0;
        fit_width_ = 0;
        combat_ = {};
        fight_start_.reset();
    }

    // --- chat -----------------------------------------------------------------------------------

    std::wstring Line(uint32_t agent_id, const Stats& s, int rank, float combat_s) const
    {
        const auto& e = s.total;
        const double pct = total_ ? 100.0 * e.damage / total_ : 0.0;
        uint8_t prim = e.primary, sec = e.secondary;
        if (const auto it = entries_.find(agent_id); it != entries_.end()) {
            prim = it->second.primary;
            sec = it->second.secondary;
        }
        std::string line = std::format("#{:2} ~ {:4.1f}% ~ {}/{} {} {}", rank, pct, kProf[std::min<size_t>(prim, 10)], kProf[std::min<size_t>(sec, 10)],
                                       NameOf(agent_id), e.damage);
        if (s.extra) line += std::format(" (+{} companions)", s.extra);
        if (settings_.show_dps && combat_s > 0) line += std::format(" ~ {:.0f}/s", e.damage / combat_s);
        if (settings_.show_healing_total && Healing(e)) line += std::format(" ~ heal {}", Healing(e));
        if (settings_.show_prevented && Prevented(e)) line += std::format(" ~ prevented {}", Prevented(e));
        if (settings_.show_condi_removal && e.condi_removed) line += std::format(" ~ condi {}", e.condi_removed);
        if (settings_.show_hex_removal && e.hex_removed) line += std::format(" ~ hex {}", e.hex_removed);
        return text::Widen(line);
    }

    // Members ranked in /dmg: the party plus, when companions are not added to their owner, companions with an own entry.
    std::vector<std::pair<uint32_t, Stats>> Ranking() const
    {
        std::set<uint32_t> ids(party_.begin(), party_.end());
        for (const auto& [id, e] : entries_) {
            if (!owner_.contains(id) || !settings_.combine_companions) ids.insert(id);
        }
        if (settings_.combine_companions) {
            for (const auto& [id, owner] : owner_) ids.erase(id);
        }
        std::set<uint32_t> own_entry;
        for (const auto& [id, e] : entries_) own_entry.insert(id);
        std::vector<std::pair<uint32_t, Stats>> out;
        for (const auto id : ids) {
            auto s = Collect(id, own_entry);
            if (s.total.damage || s.extra || s.total.healing || Prevented(s.total) || s.total.condi_removed || s.total.hex_removed) out.emplace_back(id, std::move(s));
        }
        std::ranges::sort(out, [](const auto& a, const auto& b) { return a.second.total.damage > b.second.total.damage; });
        return out;
    }

    void PostOneLocked(uint32_t agent_id)
    {
        const auto ranking = Ranking();
        const auto it = std::ranges::find(ranking, agent_id, &std::pair<uint32_t, Stats>::first);
        if (it == ranking.end()) return;
        game_util::QueueChat('#', Line(agent_id, it->second, static_cast<int>(it - ranking.begin()) + 1, CombatSeconds()));
    }

    void OnCommand(int argc, const LPWSTR* argv)
    {
        const std::wstring arg = argc > 1 ? argv[1] : L"";
        if (arg == L"reset") {
            Reset();
            sdk::Toast(sdk::LogLevel::Info, "Damage reset");
            return;
        }
        std::scoped_lock lock(mutex_);
        if (arg == L"me" || arg == L"self") {
            PostOneLocked(GW::Agents::GetControlledCharacterId());
            return;
        }
        const float combat_s = CombatSeconds();
        int rank = 0;
        for (const auto& [id, s] : Ranking()) {
            if (s.total.damage == 0 && s.extra == 0) continue;
            game_util::QueueChat('#', Line(id, s, ++rank, combat_s));
        }
        if (rank) game_util::QueueChat('#', combat_s > 0 ? std::format(L"Total ~ {} ~ {:.0f}/s", total_, total_ / combat_s) : std::format(L"Total ~ {}", total_));
    }

    GW::HookEntry modifier_entry_;
    GW::HookEntry value_entry_;
    GW::HookEntry value_target_entry_;
    GW::HookEntry map_entry_;
    GW::HookEntry chat_entry_;
    std::recursive_mutex mutex_;
    std::map<uint32_t, Entry> entries_;
    std::map<uint32_t, Entry> retired_;           // owner -> totals of companions that are gone
    std::map<uint32_t, uint32_t> owner_;          // companion -> owning party member
    std::set<uint32_t> seen_;                     // companion candidates already looked at
    std::map<uint32_t, Clock::time_point> last_cast_;
    std::map<uint32_t, uint8_t> pending_;         // caster -> removal flags of the skill being cast
    std::map<uint32_t, std::pair<uint32_t, uint32_t>> casting_; // caster -> {skill, target} being cast
    std::map<uint32_t, PipTarget> pip_targets_;   // target -> degen/regen effects of tracked casters on it
    Clock::time_point last_pip_update_{};
    std::map<uint32_t, std::vector<Guard>> guards_;  // ally -> protections of tracked casters on them
    std::map<uint32_t, SpiritGuard> spirit_guards_;  // protective spirit -> owner
    std::map<uint64_t, float> raw_estimate_;         // attacker (<< 1 | armor-ignoring) -> usual damage before mitigation
    std::map<uint32_t, std::pair<uint32_t, Clock::time_point>> last_skill_; // caster -> last skill that landed
    bool initial_scan_ = true;
    std::map<uint32_t, uint32_t> hp_nm_, hp_hm_;
    std::vector<uint32_t> party_;
    std::vector<uint32_t> core_;
    uint32_t post_request_ = 0;
    float fit_width_ = 0; // width the bar texts needed so far (pixels)
    uint64_t total_ = 0;
    Clock::duration combat_{};
    std::optional<Clock::time_point> fight_start_;
    Clock::time_point last_hit_{};
};

}

sdk::IModule* CreateDamage()
{
    return new Damage();
}

}
