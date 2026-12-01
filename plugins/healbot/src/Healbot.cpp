// Healbot grid ("party skill grid") from the GWR Hub app, as a GWR Tools plugin.
//
// A grid placed over the party window: row = party member, column = skill. A click on
// cell (row, col) first selects that party member and, `delay_ms` later, uses the skill.
//   direct mode: GW::Agents::ChangeTarget + GW::SkillbarMgr::UseSkill (no key bindings needed)
//   keys mode:   presses the row's select key, then the column's skill key (exactly like the app)
// Edit mode: drag to move, right/bottom edge and corner to resize, lock (top right) to fix it.
// Locked: position fixed, faint look, cells are live.

#include "HealbotLayout.h"
#include "HealbotPresets.h"
#include "KeySender.h"
#include "Party.h"

#include <gwr/KeyNames.h>
#include <gwr/sdk/ModuleBase.h>
#include <gwr/ui/Icons.h>
#include <gwr/ui/Theme.h>
#include <gwr/ui/Widgets.h>

#include <imgui.h>
#include <imgui_stdlib.h>

#include <chrono>
#include <cmath>
#include <format>
#include <mutex>

namespace gwr::healbot {

inline namespace healbot_impl {

namespace L = layout;

struct HealbotSettings {
    bool edit_mode = true;  // newly enabled: start in edit mode to align it over the party window
    Preset grid;
    std::vector<Preset> presets;
};

constexpr int64_t kMinLockMs = 100;
constexpr int64_t kWatchdogMs = 1500;
constexpr int64_t kFlashMs = 160;
constexpr float kMinCellW = 16, kMinCellH = 12, kMinW = 72, kMinH = 36;
constexpr float kLockButton = 32, kCorner = 28, kEdge = 16, kToggle = 36;

int64_t NowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

ImU32 Argb(uint32_t c)
{
    return IM_COL32((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF, (c >> 24) & 0xFF);
}

enum class Zone { None, Move, Lock, ResizeBoth, ResizeW, ResizeH };
enum class Stage { Idle, Select, Skill, Cooldown };

class Healbot final : public sdk::ModuleBase<HealbotSettings> {
public:
    Healbot() : ModuleBase("healbot") {}

    void OnSettingsLoaded() override
    {
        settings_.grid.Sanitize();
        for (auto& p : settings_.presets) p.Sanitize();
        Sort(settings_.presets);
    }

    void __cdecl Terminate() override { Cancel(); }

    // ------------------------------------------------------------------ game thread

    void __cdecl Update(float) override
    {
        std::scoped_lock lock(mutex_);
        if (stage_ == Stage::Idle) return;
        const int64_t now = NowMs();
        if (now - started_ms_ > kWatchdogMs) {
            sdk::Log(sdk::LogLevel::Warn, id_, "key sequence timed out, releasing grid");
            CancelLocked();
            return;
        }
        switch (stage_) {
        case Stage::Select:
            if (keys_mode_) {
                std::string error;
                if (!SendKeys(select_, &error)) {
                    sdk::Toast(sdk::LogLevel::Warn, "Healbot: select key failed (" + error + ")");
                    FlashLocked(row_, col_, true);
                    CancelLocked();
                    return;
                }
            }
            else {
                party::SelectTarget(agent_);
            }
            stage_ = Stage::Skill;
            due_ms_ = now + settings_.grid.delay_ms;
            break;
        case Stage::Skill:
            if (now < due_ms_) return;
            if (keys_mode_) SendKeys(skill_);
            else party::UseSkill(slot_, agent_);
            stage_ = Stage::Cooldown;
            due_ms_ = started_ms_ + kMinLockMs;
            break;
        case Stage::Cooldown:
            if (now >= due_ms_) CancelLocked();
            break;
        case Stage::Idle:
            break;
        }
    }

    // ------------------------------------------------------------------ render thread

    void __cdecl Draw(bool* visible) override
    {
        const auto* vp = ImGui::GetMainViewport();
        const int screen_w = static_cast<int>(vp->Size.x);
        const int screen_h = static_cast<int>(vp->Size.y);
        if (screen_w <= 0 || screen_h <= 0) return;
        const float s = sdk::Scale();
        EnsureRect(screen_w, screen_h, s);
        FollowInstance(visible);

        auto& g = settings_.grid;
        const auto r = L::FitRect(g.rect[0], g.rect[1], g.rect[2], g.rect[3], MinW(s), MinH(s), screen_w, screen_h);
        DrawToggle(visible, r, s, screen_w, screen_h);
        if (*visible) DrawGrid(r, s, screen_w, screen_h);
    }

    void __cdecl DrawSettings() override
    {
        auto& g = settings_.grid;
        bool changed = false;
        const float s = sdk::Scale();

        ImGui::TextUnformatted("When a cell is clicked");
        bool direct = g.mode != "keys";
        if (ImGui::RadioButton("Target + skill directly (recommended)", direct)) {
            g.mode = "direct";
            changed = true;
        }
        ui::HelpTooltip("Selects the party member and uses the skill slot through the game API. No key bindings needed.");
        if (ImGui::RadioButton("Press select key, then skill key (like the GWR Hub app)", !direct)) {
            g.mode = "keys";
            changed = true;
        }
        ui::HelpTooltip("Presses your own key for \"select party member N\", then the skill key. Needs those bindings in the game's options.");
        direct = g.mode != "keys";

        ImGui::Spacing();
        if (ui::ToggleSwitch("##edit", &settings_.edit_mode)) {
            Cancel();
            changed = true;
        }
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Edit layout (move / resize)");
        ui::TextSecondary("Show or hide the grid with the eye above it or with its icon in the Ctrl+F12 bar.");

        ImGui::Spacing();
        ImGui::SetNextItemWidth(160 * s);
        if (ImGui::SliderInt("Party members (rows)", &g.rows, L::kMinRows, L::kMaxRows)) changed = OnGeometryChanged();
        ImGui::SetNextItemWidth(160 * s);
        if (ImGui::SliderInt("Skills (columns)", &g.cols, L::kMinCols, L::kMaxCols)) changed = OnGeometryChanged();
        ImGui::SetNextItemWidth(160 * s);
        if (ImGui::SliderInt("Delay select -> skill", &g.delay_ms, L::kMinDelayMs, L::kMaxDelayMs, "%d ms")) {
            g.delay_ms = L::Clamp((g.delay_ms + L::kDelayStepMs / 2) / L::kDelayStepMs * L::kDelayStepMs, L::kMinDelayMs, L::kMaxDelayMs);
            changed = true;
        }

        if (ui::SecondaryButton("Align to party window", "grid")) {
            if (const auto rect = party::HealthBarsRect()) {
                const auto* vp = ImGui::GetMainViewport();
                const int members = static_cast<int>(party::MemberAgentIds().size());
                if (members > 0) g.rows = L::Clamp(members, L::kMinRows, L::kMaxRows);
                g.Sanitize();
                g.rect = {static_cast<int>(rect->x - vp->Pos.x), static_cast<int>(rect->y - vp->Pos.y), static_cast<int>(rect->w),
                          static_cast<int>(rect->h)};
                changed = true;
                sdk::Toast(sdk::LogLevel::Info, std::format("Healbot: aligned to the party window ({} rows)", g.rows));
            }
            else {
                sdk::Toast(sdk::LogLevel::Warn, "Healbot: party window not found. Open it, or place the grid by hand in edit mode.");
            }
        }

        ImGui::SeparatorText(direct ? "Columns (skill slot, color)" : "Columns (skill key, color)");
        if (ImGui::BeginTable("##cols", 3, ImGuiTableFlags_SizingFixedFit)) {
            for (int c = 0; c < g.cols; ++c) {
                ImGui::PushID(c);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::Text("%d", c + 1);
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(110 * s);
                if (direct) {
                    changed |= ImGui::SliderInt("##slot", &g.slots[static_cast<size_t>(c)], 1, 8, "Skill %d");
                }
                else {
                    changed |= ImGui::InputTextWithHint("##key", "e.g. 1", &g.keys[static_cast<size_t>(c)]);
                    if (const auto err = KeyError(g.keys[static_cast<size_t>(c)]); !err.empty()) ui::HelpTooltip(err.c_str());
                }
                ImGui::TableNextColumn();
                changed |= ColorPicker(g.colors[static_cast<size_t>(c)], s);
                ImGui::PopID();
            }
            ImGui::EndTable();
        }

        if (!direct) {
            ImGui::SeparatorText("Select keys (rows)");
            ui::TextSecondary("Your in-game key for \"select party member N\", e.g. F1.");
            for (int r = 0; r < g.rows; ++r) {
                ImGui::PushID(100 + r);
                ImGui::SetNextItemWidth(110 * s);
                changed |= ImGui::InputTextWithHint(std::format("Party member {}", r + 1).c_str(), "e.g. F1", &g.row_keys[static_cast<size_t>(r)]);
                const auto err = g.row_keys[static_cast<size_t>(r)].empty() ? std::string("no select key") : KeyError(g.row_keys[static_cast<size_t>(r)]);
                if (!err.empty()) {
                    ImGui::SameLine();
                    ImGui::TextColored(ui::ToVec4(ui::color::Error), "%s", err.c_str());
                }
                ImGui::PopID();
            }
        }

        DrawPresets(changed);
        if (changed) RequestSave();
    }

private:
    // ------------------------------------------------------------------ geometry

    int MinW(float s) const { return L::MinSize(settings_.grid.cols, static_cast<int>(kMinCellW * s), static_cast<int>(kMinW * s)); }
    int MinH(float s) const { return L::MinSize(settings_.grid.rows, static_cast<int>(kMinCellH * s), static_cast<int>(kMinH * s)); }

    void EnsureRect(int screen_w, int screen_h, float s)
    {
        auto& g = settings_.grid;
        if (g.rect.size() == 4) return;
        // Default: left, a bit above the middle, where the party window usually is.
        const auto r = L::FitRect(static_cast<int>(16 * s), screen_h / 4, static_cast<int>(56 * s) * g.cols, static_cast<int>(30 * s) * g.rows,
                                  MinW(s), MinH(s), screen_w, screen_h);
        g.rect = {r[0], r[1], r[2], r[3]};
    }

    bool OnGeometryChanged()
    {
        Cancel();
        settings_.grid.Sanitize();
        return true;
    }

    Zone ZoneAt(float x, float y, float w, float h, float s) const
    {
        const float lock = std::min(kLockButton * s, std::min(w / 3.0f, h / 2.0f));
        if (x >= w - lock && y <= lock) return Zone::Lock;
        const float corner = std::max(std::min(kCorner * s, std::min(w / 3.0f, h / 2.0f)), 20.0f * s);
        if (x >= w - corner && y >= h - corner) return Zone::ResizeBoth;
        if (x >= w - std::min(kEdge * s, w / 4.0f)) return Zone::ResizeW;
        if (y >= h - std::min(kEdge * s, h / 4.0f)) return Zone::ResizeH;
        return Zone::Move;
    }

    // ------------------------------------------------------------------ eye toggle

    // Hide the grid when entering an outpost, show it again when leaving for an explorable
    // area. Only acts on the transition, so the eye can still override it inside a zone.
    void FollowInstance(bool* visible)
    {
        const auto now = party::CurrentInstance();
        if (now == party::Instance::Loading || now == last_instance_) return;
        last_instance_ = now;
        *visible = now == party::Instance::Explorable;
    }

    void DrawToggle(bool* visible, const L::Rect& r, float s, int screen_w, int screen_h)
    {
        const int size = static_cast<int>(kToggle * s);
        const auto anchor = L::ToggleAnchor(r[0], r[1], r[2], r[3], size, screen_w, screen_h);
        const auto* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + static_cast<float>(anchor[0]), vp->Pos.y + static_cast<float>(anchor[1])));
        ImGui::SetNextWindowSize(ImVec2(static_cast<float>(size), static_cast<float>(size)));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::Begin("##healbot_eye", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
        ImGui::PopStyleVar();
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float fs = static_cast<float>(size);
        if (ImGui::InvisibleButton("##eye", ImVec2(fs, fs))) *visible = !*visible;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(*visible ? "Hide healbot grid" : "Show healbot grid");
        const bool pressed = ImGui::IsItemActive();
        auto* draw = ImGui::GetWindowDrawList();
        const ImVec2 c(p.x + fs / 2, p.y + fs / 2);
        const float radius = fs / 2 - 2 * s;
        draw->AddCircleFilled(c, radius, pressed ? IM_COL32(0x12, 0x13, 0x17, 0xE6) : *visible ? IM_COL32(0x12, 0x13, 0x17, 0xB3) : IM_COL32(0x12, 0x13, 0x17, 0x80));
        draw->AddCircle(c, radius, *visible ? ui::color::Accent : ui::color::Hairline, 0, 1.5f * s);
        ui::DrawIcon(draw, *visible ? "eye" : "eye-off", c, std::min(20.0f * s, radius * 1.4f), *visible ? ui::color::Accent : ui::color::TextSecondary);
        ImGui::End();
    }

    // ------------------------------------------------------------------ grid

    void DrawGrid(const L::Rect& r, float s, int screen_w, int screen_h)
    {
        auto& g = settings_.grid;
        const bool edit = settings_.edit_mode;
        const auto* vp = ImGui::GetMainViewport();
        const float w = static_cast<float>(r[2]);
        const float h = static_cast<float>(r[3]);
        ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + static_cast<float>(r[0]), vp->Pos.y + static_cast<float>(r[1])));
        ImGui::SetNextWindowSize(ImVec2(w, h));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::Begin("##healbot_grid", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
        ImGui::PopStyleVar(2);

        const ImVec2 origin = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##grid", ImVec2(w, h));
        const auto& io = ImGui::GetIO();
        const ImVec2 local(io.MousePos.x - origin.x, io.MousePos.y - origin.y);
        if (edit) HandleEditInput(local, s, screen_w, screen_h);
        else HandleLockInput(local, w, h);

        int hover_row = -1, hover_col = -1;
        if (!edit && ImGui::IsItemHovered() && stage_ == Stage::Idle) {
            hover_row = L::RowAt(local.y, r[3], g.rows);
            hover_col = L::ColAt(local.x, r[2], g.cols);
        }
        if (edit && ImGui::IsItemHovered()) {
            switch (ZoneAt(local.x, local.y, w, h, s)) {
            case Zone::ResizeBoth: ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE); break;
            case Zone::ResizeW: ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW); break;
            case Zone::ResizeH: ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS); break;
            case Zone::Move: ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll); break;
            case Zone::Lock:
            case Zone::None: break;
            }
            if (ZoneAt(local.x, local.y, w, h, s) == Zone::Lock) ImGui::SetTooltip("Lock the grid");
        }

        Paint(ImGui::GetWindowDrawList(), origin, r[2], r[3], s, hover_row, hover_col);
        ImGui::End();
    }

    void HandleEditInput(ImVec2 local, float s, int screen_w, int screen_h)
    {
        auto& rect = settings_.grid.rect;
        const auto& io = ImGui::GetIO();
        if (ImGui::IsItemActivated()) {
            zone_ = ZoneAt(local.x, local.y, static_cast<float>(rect[2]), static_cast<float>(rect[3]), s);
            drag_start_ = io.MousePos;
            start_rect_ = {rect[0], rect[1], rect[2], rect[3]};
            moved_ = false;
        }
        if (ImGui::IsItemActive() && zone_ != Zone::None) {
            const int dx = static_cast<int>(std::round(io.MousePos.x - drag_start_.x));
            const int dy = static_cast<int>(std::round(io.MousePos.y - drag_start_.y));
            if (!moved_ && (std::abs(dx) > 4 * s || std::abs(dy) > 4 * s)) moved_ = true;
            if (moved_ && zone_ != Zone::Lock) {
                const auto& st = start_rect_;
                L::Rect n{};
                switch (zone_) {
                case Zone::ResizeBoth: n = L::ResizeRect(st[0], st[1], st[2] + dx, st[3] + dy, MinW(s), MinH(s), screen_w, screen_h); break;
                case Zone::ResizeW: n = L::ResizeRect(st[0], st[1], st[2] + dx, st[3], MinW(s), MinH(s), screen_w, screen_h); break;
                case Zone::ResizeH: n = L::ResizeRect(st[0], st[1], st[2], st[3] + dy, MinW(s), MinH(s), screen_w, screen_h); break;
                default: n = L::FitRect(st[0] + dx, st[1] + dy, st[2], st[3], MinW(s), MinH(s), screen_w, screen_h); break;
                }
                rect = {n[0], n[1], n[2], n[3]};
            }
        }
        if (ImGui::IsItemDeactivated()) {
            if (zone_ == Zone::Lock && !moved_) {
                settings_.edit_mode = false;
                RequestSave();
            }
            else if (moved_) {
                RequestSave();
            }
            zone_ = Zone::None;
        }
    }

    void HandleLockInput(ImVec2 local, float w, float h)
    {
        auto& g = settings_.grid;
        if (ImGui::IsItemActivated()) {
            pressed_row_ = pressed_col_ = -1;
            if (stage_ == Stage::Idle) {
                pressed_row_ = L::RowAt(local.y, static_cast<int>(h), g.rows);
                pressed_col_ = L::ColAt(local.x, static_cast<int>(w), g.cols);
            }
        }
        if (ImGui::IsItemDeactivated()) {
            const int r = pressed_row_, c = pressed_col_;
            pressed_row_ = pressed_col_ = -1;
            if (r >= 0 && c >= 0 && stage_ == Stage::Idle) OnCellClicked(r, c);
        }
    }

    void Paint(ImDrawList* d, ImVec2 o, int iw, int ih, float s, int hover_row, int hover_col)
    {
        const auto& g = settings_.grid;
        const bool edit = settings_.edit_mode;
        const float w = static_cast<float>(iw), h = static_cast<float>(ih);
        auto P = [&](float x, float y) { return ImVec2(o.x + x, o.y + y); };

        d->AddRectFilled(P(0, 0), P(w, h), Argb(edit ? 0x33121317 : 0x0D121317));
        for (int c = 0; c < g.cols; ++c) {
            const auto tint = L::ColumnTintArgb(g.colors[static_cast<size_t>(c)]);
            if (tint) d->AddRectFilled(P(L::LineAt(c, iw, g.cols), 0), P(L::LineAt(c + 1, iw, g.cols), h), Argb(tint));
        }

        auto cell = [&](int row, int col, uint32_t argb) {
            if (row < 0 || col < 0 || row >= g.rows || col >= g.cols) return;
            d->AddRectFilled(P(L::LineAt(col, iw, g.cols), L::LineAt(row, ih, g.rows)), P(L::LineAt(col + 1, iw, g.cols), L::LineAt(row + 1, ih, g.rows)),
                             Argb(argb));
        };
        cell(hover_row, hover_col, 0x26E3B341);
        cell(pressed_row_, pressed_col_, 0x73E3B341);
        {
            std::scoped_lock lock(mutex_);
            if (stage_ != Stage::Idle) cell(row_, col_, 0x99E3B341);
            if (flash_row_ >= 0 && NowMs() < flash_until_) cell(flash_row_, flash_col_, flash_error_ ? 0xB3FF6B5E : 0x99E3B341);
        }

        const float stroke = 1.5f * s;
        for (int r = 1; r < g.rows; ++r) {
            const float y = L::LineAt(r, ih, g.rows);
            d->AddLine(P(0, y), P(w, y), Argb(edit ? 0xE6E3B341 : 0xB3E3B341), stroke);
        }
        for (int c = 1; c < g.cols; ++c) {
            const float x = L::LineAt(c, iw, g.cols);
            d->AddLine(P(x, 0), P(x, h), Argb(edit ? 0xB3FFFFFF : 0x8CE3B341), stroke);
        }
        const float border = 2.0f * s;
        d->AddRect(P(border / 2, border / 2), P(w - border / 2, h - border / 2), edit ? ui::color::Accent : Argb(0xE6E3B341), 0.0f, border);

        DrawCellLabels(d, o, iw, ih, s);
        if (edit) {
            DrawRowLabels(d, o, ih, s);
            DrawHandles(d, o, w, h, s);
        }
    }

    void ShadowText(ImDrawList* d, ImFont* font, float size, ImVec2 pos, ImU32 color, const char* text) const
    {
        d->AddText(font, size, ImVec2(pos.x + 1, pos.y + 1), IM_COL32(0, 0, 0, 0xE6), text);
        d->AddText(font, size, pos, color, text);
    }

    void DrawCellLabels(ImDrawList* d, ImVec2 o, int iw, int ih, float s)
    {
        const auto& g = settings_.grid;
        const bool edit = settings_.edit_mode;
        const float cell_w = static_cast<float>(iw) / static_cast<float>(g.cols);
        const float cell_h = static_cast<float>(ih) / static_cast<float>(g.rows);
        const float size = std::min(cell_h * 0.45f, 12.0f * s);
        if (size < 7.0f * s) return;
        ImFont* font = sdk::Host().font_bold;
        ImGui::PushFont(font, size);
        for (int c = 0; c < g.cols; ++c) {
            const std::string label = ColumnLabel(c);
            const ImVec2 ts = ImGui::CalcTextSize(label.c_str());
            if (ts.x > cell_w - 4 * s) continue;
            const float cx = (static_cast<float>(c) + 0.5f) * cell_w;
            for (int r = 0; r < g.rows; ++r) {
                if (edit && c == 0 && g.cols > 1) continue;  // keep room for the row label
                const float cy = L::RowCenterY(r, ih, g.rows);
                ShadowText(d, font, size, ImVec2(o.x + cx - ts.x / 2, o.y + cy - ts.y / 2), Argb(edit ? 0xFFF5F3EE : 0xF2FFE08A), label.c_str());
            }
        }
        ImGui::PopFont();
    }

    void DrawRowLabels(ImDrawList* d, ImVec2 o, int ih, float s)
    {
        const auto& g = settings_.grid;
        const float cell_h = static_cast<float>(ih) / static_cast<float>(g.rows);
        const float size = std::min(cell_h * 0.45f, 11.0f * s);
        if (size < 7.0f * s) return;
        ImFont* font = sdk::Host().font_bold;
        const bool keys_mode = g.mode == "keys";
        const auto members = keys_mode ? std::vector<uint32_t>{} : party::MemberAgentIds();
        ImGui::PushFont(font, size);
        for (int r = 0; r < g.rows; ++r) {
            std::string label;
            bool ok;
            if (keys_mode) {
                const auto& t = g.row_keys[static_cast<size_t>(r)];
                const auto k = keys::Parse(t);
                ok = !t.empty() && k.valid();
                label = t.empty() ? "–" : ok ? k.label : "?";
            }
            else {
                ok = static_cast<size_t>(r) < members.size();
                label = std::format("{}", r + 1);
            }
            const float cy = L::RowCenterY(r, ih, g.rows);
            const float th = ImGui::GetTextLineHeight();
            ShadowText(d, font, size, ImVec2(o.x + 4 * s, o.y + cy - th / 2), ok ? ui::color::Accent : ui::color::Error, label.c_str());
        }
        ImGui::PopFont();
    }

    void DrawHandles(ImDrawList* d, ImVec2 o, float w, float h, float s) const
    {
        auto P = [&](float x, float y) { return ImVec2(o.x + x, o.y + y); };
        const float corner = std::min(kCorner * s, std::min(w / 3.0f, h / 2.0f));
        d->AddTriangleFilled(P(w, h - corner), P(w, h), P(w - corner, h), ui::color::Accent);

        const float grip = 4.0f * s;
        const float len = std::min(24.0f * s, std::min(w, h) / 3.0f);
        d->AddRectFilled(P(w - grip, h / 2 - len / 2), P(w, h / 2 + len / 2), Argb(0xE6E3B341), grip / 2);
        d->AddRectFilled(P(w / 2 - len / 2, h - grip), P(w / 2 + len / 2, h), Argb(0xE6E3B341), grip / 2);

        const float dot = 1.5f * s, gap = 5.0f * s, gy = std::min(6.0f * s, h / 6.0f);
        for (int i = -1; i <= 1; ++i) {
            d->AddCircleFilled(P(w / 2 + static_cast<float>(i) * gap, gy), dot, Argb(0xCCF5F3EE));
            d->AddCircleFilled(P(w / 2 + static_cast<float>(i) * gap, gy + gap * 0.8f), dot, Argb(0xCCF5F3EE));
        }

        const float size = std::min(kLockButton * s, std::min(w / 3.0f, h / 2.0f));
        const ImVec2 c = P(w - size / 2, size / 2);
        d->AddCircleFilled(c, size / 2 - 2 * s, ui::color::Accent);
        ui::DrawIcon(d, "lock", c, size * 0.55f, ui::color::OnAccent);
    }

    // ------------------------------------------------------------------ actions

    std::string ColumnLabel(int c) const
    {
        const auto& g = settings_.grid;
        if (g.mode != "keys") return std::to_string(g.slots[static_cast<size_t>(c)]);
        const auto& t = g.keys[static_cast<size_t>(c)];
        if (t.empty()) return "–";
        const auto k = keys::Parse(t);
        return k.valid() ? k.label : "?";
    }

    static std::string KeyError(const std::string& text)
    {
        if (text.empty()) return "no key";
        const auto k = keys::Parse(text);
        return k.valid() ? std::string{} : k.error;
    }

    void OnCellClicked(int row, int col)
    {
        auto& g = settings_.grid;
        if (!sdk::GameplayAllowed()) {
            sdk::Toast(sdk::LogLevel::Warn, "Healbot: paused here (PvP, loading screen or character select)");
            return;
        }
        std::scoped_lock lock(mutex_);
        if (stage_ != Stage::Idle) return;
        keys_mode_ = g.mode == "keys";
        if (keys_mode_) {
            const auto& select_text = g.row_keys[static_cast<size_t>(row)];
            select_ = keys::Parse(select_text);
            if (select_text.empty() || !select_.valid()) {
                sdk::Toast(sdk::LogLevel::Warn, std::format("Healbot: party member {} has no valid select key", row + 1));
                FlashLocked(row, col, true);
                return;
            }
            skill_ = keys::Parse(g.keys[static_cast<size_t>(col)]);
            if (!skill_.valid()) {
                sdk::Toast(sdk::LogLevel::Warn, std::format("Healbot: column {} has no valid key", col + 1));
                FlashLocked(row, col, true);
                return;
            }
        }
        else {
            const auto members = party::MemberAgentIds();
            if (static_cast<size_t>(row) >= members.size()) {
                sdk::Toast(sdk::LogLevel::Warn, std::format("Healbot: there is no party member {}", row + 1));
                FlashLocked(row, col, true);
                return;
            }
            agent_ = members[static_cast<size_t>(row)];
            slot_ = g.slots[static_cast<size_t>(col)];
        }
        row_ = row;
        col_ = col;
        started_ms_ = NowMs();
        stage_ = Stage::Select;
    }

    void FlashLocked(int row, int col, bool error)
    {
        flash_row_ = row;
        flash_col_ = col;
        flash_error_ = error;
        flash_until_ = NowMs() + kFlashMs * (error ? 2 : 1);
    }

    void CancelLocked()
    {
        stage_ = Stage::Idle;
        row_ = col_ = -1;
    }

    void Cancel()
    {
        std::scoped_lock lock(mutex_);
        CancelLocked();
    }

    bool ColorPicker(int& color, float s)
    {
        bool changed = false;
        for (int i = 0; i < L::ColumnColorCount(); ++i) {
            if (i) ImGui::SameLine(0, 4 * s);
            ImGui::PushID(i);
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const float size = ImGui::GetFrameHeight() * 0.8f;
            if (ImGui::InvisibleButton("##c", ImVec2(size, size))) {
                color = i;
                changed = true;
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", L::kColorNames[static_cast<size_t>(i)]);
            auto* d = ImGui::GetWindowDrawList();
            const ImVec2 c(p.x + size / 2, p.y + size / 2);
            if (i == L::kColorNone) {
                d->AddCircle(c, size / 2 - 2, ui::color::TextSecondary, 0, 1.5f);
                d->AddLine(ImVec2(c.x - size / 3, c.y + size / 3), ImVec2(c.x + size / 3, c.y - size / 3), ui::color::TextSecondary, 1.5f);
            }
            else {
                d->AddCircleFilled(c, size / 2 - 2, Argb(L::ColumnSwatchArgb(i)));
            }
            if (color == i) d->AddCircle(c, size / 2, ui::color::Accent, 0, 2.0f);
            ImGui::PopID();
        }
        return changed;
    }

    void DrawPresets(bool& changed)
    {
        ImGui::SeparatorText("Saved configurations");
        const float s = sdk::Scale();
        ImGui::SetNextItemWidth(180 * s);
        ImGui::InputTextWithHint("##preset_name", "Name", &preset_name_);
        ImGui::SameLine();
        if (ui::PrimaryButton("Save", "save")) {
            Preset p = settings_.grid;
            p.name = NormalizeName(preset_name_);
            if (const auto err = ValidateName(p.name); !err.empty()) {
                sdk::Toast(sdk::LogLevel::Warn, err);
            }
            else {
                p.Sanitize();
                switch (Put(settings_.presets, p)) {
                case PutResult::Added: sdk::Toast(sdk::LogLevel::Info, "Healbot: saved \"" + p.name + "\""); break;
                case PutResult::Replaced: sdk::Toast(sdk::LogLevel::Info, "Healbot: updated \"" + p.name + "\""); break;
                case PutResult::Full: sdk::Toast(sdk::LogLevel::Warn, std::format("Healbot: at most {} configurations", kMaxPresets)); break;
                }
                changed = true;
            }
        }
        ui::TextSecondary("Saving under an existing name (any case) overwrites it. Click a name to put it into the field.");

        std::string remove;
        for (const auto& p : settings_.presets) {
            ImGui::PushID(p.name.c_str());
            if (ImGui::Selectable(p.name.c_str(), false, ImGuiSelectableFlags_AllowOverlap, ImVec2(ImGui::GetContentRegionAvail().x - 120 * s, 0))) {
                preset_name_ = p.name;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Load")) {
                Cancel();
                const auto keep_rect = settings_.grid.rect;
                settings_.grid = p;
                if (settings_.grid.rect.empty()) settings_.grid.rect = keep_rect;
                settings_.grid.name.clear();
                changed = true;
                sdk::Toast(sdk::LogLevel::Info, "Healbot: loaded \"" + p.name + "\"");
            }
            ImGui::SameLine();
            const bool armed = delete_armed_ == p.name;
            if (ImGui::SmallButton(armed ? "Delete?" : "X")) {
                if (armed) remove = p.name;
                else delete_armed_ = p.name;
            }
            ImGui::PopID();
        }
        if (!remove.empty()) {
            Remove(settings_.presets, remove);
            delete_armed_.clear();
            changed = true;
        }
    }

    std::mutex mutex_;
    Stage stage_ = Stage::Idle;
    bool keys_mode_ = false;
    keys::Result select_;
    keys::Result skill_;
    uint32_t agent_ = 0;
    int slot_ = 1;
    int row_ = -1, col_ = -1;
    int64_t started_ms_ = 0;
    int64_t due_ms_ = 0;

    int flash_row_ = -1, flash_col_ = -1;
    bool flash_error_ = false;
    int64_t flash_until_ = 0;

    int pressed_row_ = -1, pressed_col_ = -1;
    Zone zone_ = Zone::None;
    ImVec2 drag_start_{};
    L::Rect start_rect_{};
    bool moved_ = false;

    std::string preset_name_;
    std::string delete_armed_;
    party::Instance last_instance_ = party::Instance::Loading;
};

}

}

GWR_EXPORT_PLUGIN(gwr::healbot::Healbot)
