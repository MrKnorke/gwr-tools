#include "LauncherApp.h"

#include "GamePlugins.h"

#include <gwr/KeyNames.h>
#include <gwr/Paths.h>
#include <gwr/TextUtil.h>
#include <gwr/Version.h>
#include <gwr/ui/Icons.h>
#include <gwr/ui/Theme.h>
#include <gwr/ui/Widgets.h>

#include <imgui_stdlib.h>
#include <commdlg.h>
#include <shellapi.h>

#include <algorithm>
#include <format>

namespace gwr::launcher {

namespace {
constexpr auto kSaveDelay = std::chrono::milliseconds(300);
constexpr auto kPollInterval = std::chrono::milliseconds(1000);
constexpr auto kAutoInjectDelay = std::chrono::seconds(5);

float Scale()
{
    return ImGui::GetFontSize() / ui::kFontSize;
}

bool BeginCard(const char* id, const char* title, std::string_view icon)
{
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::color::Surface);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10.0f * Scale());
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14 * Scale(), 12 * Scale()));
    const bool open = ImGui::BeginChild(id, ImVec2(0, 0),
                                        ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
    if (open) {
        ui::Icon(icon, ImGui::GetFontSize() * 1.1f, ui::color::Accent);
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::PushFont(ui::GetFonts().bold, 0.0f);
        ImGui::TextUnformatted(title);
        ImGui::PopFont();
        ImGui::Spacing();
    }
    return open;
}

void EndCard()
{
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
    ImGui::Spacing();
}

std::string FormatStarted(std::chrono::system_clock::time_point t)
{
    if (t.time_since_epoch().count() == 0) return {};
    const auto age = std::chrono::duration_cast<std::chrono::minutes>(std::chrono::system_clock::now() - t);
    if (age.count() < 1) return "started just now";
    if (age.count() < 60) return std::format("running {} min", age.count());
    return std::format("running {} h {} min", age.count() / 60, age.count() % 60);
}
}

LauncherApp::LauncherApp()
    : install_dir_(paths::InstallDir()), profile_path_(paths::ProfileFile()), core_dll_(install_dir_ / kCoreDllName)
{
    ReloadCatalog();
    LoadProfileFromDisk();
    tiles_.filter = profile_.launcher.filter;
    if (!std::filesystem::exists(profile_path_)) MarkDirty();
}

LauncherApp::~LauncherApp()
{
    // Changes made in the last moments before closing are still waiting for the save delay.
    if (dirty_) {
        dirty_since_ = Clock::time_point{};
        SaveIfDue();
    }
}

void LauncherApp::ReloadCatalog()
{
    auto scan = LoadCatalog(paths::PluginsDir());
    catalog_ = std::move(scan.modules);
    catalog_errors_ = std::move(scan.errors);
    RefreshGamePluginTiles();
}

void LauncherApp::RefreshGamePluginTiles()
{
    std::erase_if(catalog_, [](const ModuleInfo& m) { return m.game_mod; });
    for (auto& m : GamePluginModules(profile_)) catalog_.push_back(std::move(m));
    for (const auto& m : catalog_) profile_.StateFor(m);
}

void LauncherApp::LoadProfileFromDisk()
{
    Profile loaded;
    std::string error;
    if (LoadProfile(profile_path_, loaded, &error)) {
        profile_ = std::move(loaded);
    }
    else if (std::filesystem::exists(profile_path_)) {
        Notify("profile.json could not be read, using defaults: " + error, ui::color::Warning);
    }
    if (SyncBundledGamePlugins(profile_)) MarkDirty();
    RefreshGamePluginTiles();
    hotkey_text_ = profile_.bar_hotkey;
    gw_path_text_ = profile_.launcher.gw_path;
    profile_stamp_ = FileStamp(profile_path_);
}

void LauncherApp::MarkDirty()
{
    dirty_ = true;
    dirty_since_ = Clock::now();
}

void LauncherApp::SaveIfDue()
{
    if (!dirty_ || Clock::now() - dirty_since_ < kSaveDelay) return;
    profile_.launcher.filter = tiles_.filter;
    if (SaveProfile(profile_path_, profile_)) {
        profile_stamp_ = FileStamp(profile_path_);
        dirty_ = false;
    }
    else {
        Notify("Could not save settings", ui::color::Error);
        dirty_since_ = Clock::now() + std::chrono::seconds(2);
    }
}

void LauncherApp::TrackWindowPlacement(const D3D11Window& window)
{
    const HWND hwnd = window.Handle();
    if (!hwnd || IsIconic(hwnd)) return;
    auto& saved = profile_.launcher.window;
    const bool maximized = IsZoomed(hwnd) != FALSE;
    bool changed = saved.maximized != maximized;
    saved.maximized = maximized;
    RECT rect{};
    if (!maximized && GetWindowRect(hwnd, &rect)) {
        const WindowPlacement now{rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top, false};
        if (now.x != saved.x || now.y != saved.y || now.width != saved.width || now.height != saved.height) {
            saved.x = now.x;
            saved.y = now.y;
            saved.width = now.width;
            saved.height = now.height;
            changed = true;
        }
    }
    if (changed) MarkDirty();
}

void LauncherApp::Poll()
{
    const auto now = Clock::now();
    if (now < next_poll_) return;
    next_poll_ = now + kPollInterval;

    if (!dirty_) {
        const auto stamp = FileStamp(profile_path_);
        if (stamp != 0 && stamp != profile_stamp_) LoadProfileFromDisk();
    }

    clients_ = FindGameProcesses(kCoreDllName);
    std::erase_if(first_seen_, [&](const auto& kv) {
        return std::ranges::none_of(clients_, [&](const GameProcess& p) { return p.pid == kv.first; });
    });
    for (const auto& c : clients_) {
        if (!c.window) continue;
        const auto [it, inserted] = first_seen_.try_emplace(c.pid, now);
        if (profile_.launcher.auto_inject && !c.injected && c.accessible && !pending_.contains(c.pid) &&
            !auto_attempted_.contains(c.pid) && now - it->second >= kAutoInjectDelay) {
            auto_attempted_.insert(c.pid);
            StartInject(c.pid);
        }
    }
}

void LauncherApp::StartInject(DWORD pid)
{
    if (pending_.contains(pid)) return;
    pending_[pid] = PendingAction{std::async(std::launch::async, [pid, dll = core_dll_] { return Inject(pid, dll); }), false};
}

void LauncherApp::StartUnload(DWORD pid)
{
    if (pending_.contains(pid)) return;
    pending_[pid] = PendingAction{std::async(std::launch::async, [pid, dll = core_dll_] { return Unload(pid, dll); }), true};
}

void LauncherApp::CollectFinishedActions()
{
    for (auto it = pending_.begin(); it != pending_.end();) {
        if (it->second.result.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            ++it;
            continue;
        }
        const auto result = it->second.result.get();
        const auto what = it->second.unload ? "Unload" : "Start";
        Notify(std::format("{} (PID {}): {}", what, it->first, result.message), result.ok ? ui::color::Success : ui::color::Error);
        if (result.ok && !it->second.unload && profile_.launcher.close_after_inject) PostQuitMessage(0);
        it = pending_.erase(it);
        next_poll_ = Clock::now();
    }
    if (launch_.valid() && launch_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const auto result = launch_.get();
        Notify(result.message, result.ok ? ui::color::Success : ui::color::Warning);
        next_poll_ = Clock::now();
    }
}

void LauncherApp::Notify(std::string text, ImU32 color)
{
    toasts_.push_back({std::move(text), color, Clock::now() + std::chrono::seconds(6)});
}

void LauncherApp::BrowseGamePath()
{
    wchar_t file[MAX_PATH]{};
    const auto current = text::Widen(gw_path_text_);
    std::wstring initial_dir;
    if (!current.empty()) {
        const std::filesystem::path p(current);
        wcsncpy_s(file, p.filename().c_str(), _TRUNCATE);
        initial_dir = p.parent_path().wstring();
    }
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = GetActiveWindow();
    ofn.lpstrFilter = L"Guild Wars (Gw.exe)\0Gw.exe\0Programs (*.exe)\0*.exe\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrInitialDir = initial_dir.empty() ? nullptr : initial_dir.c_str();
    ofn.lpstrTitle = L"Select Gw.exe";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return;
    gw_path_text_ = text::Narrow(file);
    profile_.launcher.gw_path = gw_path_text_;
    MarkDirty();
}

void LauncherApp::LaunchGame()
{
    const std::filesystem::path exe(text::Widen(profile_.launcher.gw_path));
    std::error_code ec;
    if (exe.empty() || !std::filesystem::is_regular_file(exe, ec)) {
        Notify("Gw.exe not found, check the path", ui::color::Error);
        return;
    }
    if (launch_.valid()) return;
    // Runs off the UI thread: loading gMod and the dll plugins into the suspended game can take a moment.
    launch_ = std::async(std::launch::async, [exe, profile = profile_] {
        return LaunchGameWithPlugins(exe, profile);
    });
    Notify("Starting Guild Wars...", ui::color::Info);
}

void LauncherApp::BrowsePluginFiles()
{
    std::wstring buffer(32 * 1024, L'\0');
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = GetActiveWindow();
    ofn.lpstrFilter = L"GW Launcher plugins (*.tpf;*.zip;*.dll)\0*.tpf;*.zip;*.dll\0All files\0*.*\0";
    ofn.lpstrFile = buffer.data();
    ofn.nMaxFile = static_cast<DWORD>(buffer.size());
    const auto initial = gw_launcher_dir_.empty() ? std::wstring{} : (gw_launcher_dir_ / L"plugin").wstring();
    ofn.lpstrInitialDir = initial.empty() ? nullptr : initial.c_str();
    ofn.lpstrTitle = L"Import plugins";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_ALLOWMULTISELECT | OFN_EXPLORER;
    if (!GetOpenFileNameW(&ofn)) return;

    // Multi-select: "dir\0file1\0file2\0\0"; single file: "full path\0\0".
    std::vector<std::filesystem::path> files;
    const wchar_t* p = buffer.c_str();
    const std::filesystem::path first(p);
    p += wcslen(p) + 1;
    if (!*p) files.push_back(first);
    for (; *p; p += wcslen(p) + 1) files.push_back(first / p);
    ImportPlugins(files);
}

void LauncherApp::ImportPlugins(const std::vector<std::filesystem::path>& files)
{
    if (files.empty()) return;
    const auto report = ImportGamePlugins(files, profile_);
    RefreshGamePluginTiles();
    MarkDirty();
    std::string text = std::format("{} plugin(s) imported", report.imported);
    if (report.replaced) text += std::format(", {} updated", report.replaced);
    if (report.gmod_imported) text += ", gMod.dll set up";
    Notify(text, report.errors.empty() ? ui::color::Success : ui::color::Warning);
    for (const auto& e : report.errors) Notify(e, ui::color::Error);
}

void LauncherApp::OnDpiChanged(float scale)
{
    ui::ApplyStyle(scale);
}

void LauncherApp::Frame(const D3D11Window& window)
{
    Poll();
    CollectFinishedActions();
    TrackWindowPlacement(window);

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20 * Scale(), 16 * Scale()));
    ImGui::Begin("##root", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar(3);

    DrawHeader();
    ImGui::Spacing();

    const float sidebar_w = std::clamp(ImGui::GetContentRegionAvail().x * 0.32f, 300.0f * Scale(), 380.0f * Scale());
    const float main_w = ImGui::GetContentRegionAvail().x - sidebar_w - ImGui::GetStyle().ItemSpacing.x * 1.5f;

    ImGui::BeginGroup();
    ImGui::PushID("main");
    if (ui::DrawTileToolbar(catalog_, profile_, tiles_)) MarkDirty();
    ImGui::Spacing();
    ImGui::BeginChild("##tiles", ImVec2(main_w, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ui::TileViewOptions options;
    options.status = [&](const ModuleInfo& m) -> ui::TileStatus {
        std::error_code ec;
        if (m.game_mod) {
            if (!std::filesystem::is_regular_file(m.dll, ec)) return {"File missing", ui::color::Error};
            if (KindOf(m.dll) == GamePluginKind::Texture && !std::filesystem::is_regular_file(GModDll(), ec))
                return {"gMod.dll missing (Plugins import)", ui::color::Warning};
            return {"Loads with Play", ui::color::TextMuted};
        }
        if (!m.builtin && !std::filesystem::exists(m.dll)) return {"DLL missing", ui::color::Error};
        return {};
    };
    if (ui::DrawTileGrid(catalog_, profile_, tiles_, options).profile_changed) MarkDirty();
    if (!catalog_errors_.empty()) {
        ImGui::Spacing();
        for (const auto& e : catalog_errors_) {
            ImGui::PushStyleColor(ImGuiCol_Text, ui::color::Warning);
            ImGui::TextWrapped("Plugin skipped: %s", e.c_str());
            ImGui::PopStyleColor();
        }
    }
    ImGui::EndChild();
    ImGui::PopID();
    ImGui::EndGroup();

    ImGui::SameLine(0, ImGui::GetStyle().ItemSpacing.x * 1.5f);
    DrawSidebar(sidebar_w);
    DrawPluginsPopup();

    ImGui::End();
    DrawToasts();
    SaveIfDue();
    (void)window;
}

void LauncherApp::DrawHeader()
{
    const float s = Scale();
    const float logo = 38.0f * s;
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(pos, ImVec2(pos.x + logo, pos.y + logo), ui::color::Accent, 9.0f * s);
    ImGui::PushFont(ui::GetFonts().bold, 17.0f);
    const ImVec2 ts = ImGui::CalcTextSize("GW");
    draw->AddText(ImVec2(pos.x + (logo - ts.x) * 0.5f, pos.y + (logo - ts.y) * 0.5f), ui::color::OnAccent, "GW");
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(logo, logo));
    ImGui::SameLine(0, 12 * s);

    ImGui::BeginGroup();
    ui::Heading(kProductName, ui::kFontSizeTitle);
    int enabled = 0;
    for (const auto& m : catalog_) enabled += profile_.IsEnabled(m.id) ? 1 : 0;
    ui::TextSecondary("v%s  ·  %d of %zu modules enabled  ·  in game: %s", kVersion, enabled, catalog_.size(),
                      profile_.bar_hotkey.c_str());
    ImGui::EndGroup();

    const float button = ImGui::GetFrameHeight() * 1.15f;
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const char* play_label = "Play";
    const float play_w = ImGui::CalcTextSize(play_label).x + ImGui::GetFontSize() * 1.4f + ImGui::GetStyle().FramePadding.x * 2 + 8 * s;
    const float path_w = std::clamp(ImGui::GetWindowWidth() * 0.28f, 180.0f * s, 360.0f * s);
    const float right_w = path_w + button + play_w + 24 * s + button * 3 + spacing * 5;
    ImGui::SameLine(ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x - right_w);
    const float row_y = ImGui::GetCursorPosY() + (logo - button) * 0.5f;

    // Gw.exe path + Play
    ImGui::SetCursorPosY(row_y + (button - ImGui::GetFrameHeight()) * 0.5f);
    ImGui::SetNextItemWidth(path_w);
    if (ImGui::InputTextWithHint("##gwpath", "Path to Gw.exe", &gw_path_text_)) {
        auto trimmed = gw_path_text_;
        std::erase(trimmed, '"');
        profile_.launcher.gw_path = trimmed;
        MarkDirty();
    }
    if (ImGui::IsItemHovered() && !gw_path_text_.empty()) ImGui::SetTooltip("%s", gw_path_text_.c_str());
    ImGui::SameLine();
    ImGui::SetCursorPosY(row_y);
    if (ui::IconButton("##browse", "search", button, "Browse for Gw.exe")) BrowseGamePath();
    ImGui::SameLine();
    ImGui::SetCursorPosY(row_y + (button - ImGui::GetFrameHeight()) * 0.5f);
    if (ui::PrimaryButton(play_label, "play", ImVec2(play_w, 0), !profile_.launcher.gw_path.empty() && !launch_.valid())) LaunchGame();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        const auto active = std::ranges::count_if(profile_.launcher.game_plugins, [&](const GamePlugin& p) { return IsGamePluginEnabled(profile_, p.file); });
        if (profile_.launcher.gw_path.empty()) ImGui::SetTooltip("Set the path to Gw.exe first");
        else if (active > 0) ImGui::SetTooltip("Start Guild Wars with %d plugin(s)", static_cast<int>(active));
    }

    ImGui::SameLine(0, spacing + 24 * s);
    ImGui::SetCursorPosY(row_y);
    const auto plugin_count = std::ranges::count_if(profile_.launcher.game_plugins, [&](const GamePlugin& p) { return IsGamePluginEnabled(profile_, p.file); });
    if (ui::IconButton("##plugins", "import", button, "Plugins: import GW Launcher plugins (.tpf, .dll)", plugin_count > 0)) {
        open_plugins_ = true;
    }
    ImGui::SameLine();
    ImGui::SetCursorPosY(row_y);
    if (ui::IconButton("##reload", "refresh", button, "Rescan plugins and reload settings")) {
        ReloadCatalog();
        LoadProfileFromDisk();
        next_poll_ = Clock::now();
        Notify(std::format("{} modules found", catalog_.size()), ui::color::Info);
    }
    ImGui::SameLine();
    ImGui::SetCursorPosY(row_y);
    if (ui::IconButton("##folder", "folder", button, "Open the settings folder")) {
        ShellExecuteW(nullptr, L"open", paths::SettingsDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

void LauncherApp::DrawSidebar(float width)
{
    ImGui::BeginChild("##sidebar", ImVec2(width, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    DrawClients();

    if (const auto it = std::ranges::find(catalog_, tiles_.selected, &ModuleInfo::id); it != catalog_.end()) {
        if (BeginCard("##details", "Details", "info")) {
            if (ui::DrawModuleDetails(*it, profile_)) MarkDirty();
        }
        EndCard();
    }
    DrawBarCard();
    DrawSettingsCard();
    ImGui::EndChild();
}

void LauncherApp::DrawClients()
{
    if (BeginCard("##clients", "Guild Wars", "inject")) {
        const float s = Scale();
        if (clients_.empty()) {
            ui::TextSecondary("No Guild Wars client is running. Start the game, it shows up here within a second.");
        }
        for (const auto& c : clients_) {
            ImGui::PushID(static_cast<int>(c.pid));
            const bool busy = pending_.contains(c.pid);
            const ImU32 dot = !c.accessible ? ui::color::Error : c.injected ? ui::color::Success : ui::color::TextMuted;
            ui::StatusDot(dot, std::format("Guild Wars  ·  PID {}", c.pid).c_str());
            ImGui::Indent(ImGui::GetTextLineHeight() * 0.6f + ImGui::GetStyle().ItemInnerSpacing.x);
            const char* state = !c.accessible ? "runs as administrator"
                                : busy        ? "working..."
                                : c.injected  ? "GWR Tools active"
                                : !c.window   ? "starting..."
                                              : "ready";
            ui::TextSecondary("%s  ·  %s", state, FormatStarted(c.started).c_str());
            const float w = ImGui::GetContentRegionAvail().x;
            if (c.injected) {
                if (ui::SecondaryButton("Unload", "power", ImVec2(w, 0), !busy)) StartUnload(c.pid);
            }
            else if (ui::PrimaryButton("Start GWR Tools", "play", ImVec2(w, 0), !busy && c.accessible && c.window)) {
                StartInject(c.pid);
            }
            ImGui::Unindent(ImGui::GetTextLineHeight() * 0.6f + ImGui::GetStyle().ItemInnerSpacing.x);
            ImGui::Dummy(ImVec2(0, 4 * s));
            ImGui::PopID();
        }
        ImGui::Separator();
        auto option = [&](const char* id, const char* label, bool* value, const char* help) {
            ImGui::PushID(id);
            if (ui::ToggleSwitch("##s", value)) MarkDirty();
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(label);
            ui::HelpTooltip(help);
            ImGui::PopID();
        };
        option("auto", "Start automatically", &profile_.launcher.auto_inject,
               "While this window is open, GWR Tools starts in every Guild Wars client a few seconds after it appears.");
        option("close", "Close launcher after start", &profile_.launcher.close_after_inject,
               "Like the old toolbox launcher: start GWR Tools, then close this window.");
    }
    EndCard();
}

void LauncherApp::DrawBarCard()
{
    if (BeginCard("##bar", "Ctrl+F12 bar", "bar")) {
        const float s = Scale();
        ui::TextSecondary("Icons of enabled modules, in this order. Drag to reorder.");
        auto bar = profile_.BarModules(catalog_);
        const float icon = 34.0f * s;
        auto* draw = ImGui::GetWindowDrawList();
        const ImVec2 strip = ImGui::GetCursorScreenPos();
        const float strip_w = ImGui::GetContentRegionAvail().x;
        const int per_row = std::max(1, static_cast<int>(strip_w / (icon + 4 * s)));
        const int rows = std::max(1, (static_cast<int>(bar.size()) + per_row - 1) / per_row);
        draw->AddRectFilled(strip, ImVec2(strip.x + strip_w, strip.y + rows * (icon + 4 * s) + 4 * s), ui::color::Background, 8 * s);
        ImGui::SetCursorScreenPos(ImVec2(strip.x + 4 * s, strip.y + 4 * s));
        if (bar.empty()) ui::TextSecondary("  Nothing enabled yet.");

        for (size_t i = 0; i < bar.size(); ++i) {
            if (i % static_cast<size_t>(per_row) != 0) ImGui::SameLine(0, 4 * s);
            else if (i != 0) ImGui::SetCursorScreenPos(ImVec2(strip.x + 4 * s, ImGui::GetCursorScreenPos().y));
            const auto& m = *bar[i];
            const bool visible = profile_.modules[m.id].visible;
            ImGui::PushID(m.id.c_str());
            if (ui::IconButton("##icon", m.icon, icon, m.name.c_str(), visible)) {
                profile_.modules[m.id].visible = !visible;
                MarkDirty();
            }
            if (ImGui::BeginDragDropSource()) {
                ImGui::SetDragDropPayload("GWR_BAR", &i, sizeof(i));
                ImGui::TextUnformatted(m.name.c_str());
                ImGui::EndDragDropSource();
            }
            if (ImGui::BeginDragDropTarget()) {
                if (const auto* payload = ImGui::AcceptDragDropPayload("GWR_BAR")) {
                    const size_t from = *static_cast<const size_t*>(payload->Data);
                    std::vector<std::string> order;
                    for (const auto* b : bar) order.push_back(b->id);
                    const auto moved = order[from];
                    order.erase(order.begin() + static_cast<std::ptrdiff_t>(from));
                    order.insert(order.begin() + static_cast<std::ptrdiff_t>(std::min(i, order.size())), moved);
                    profile_.bar_order = std::move(order);
                    MarkDirty();
                }
                ImGui::EndDragDropTarget();
            }
            ImGui::PopID();
        }
        ImGui::SetCursorScreenPos(ImVec2(strip.x, strip.y + rows * (icon + 4 * s) + 10 * s));
        ImGui::Dummy(ImVec2(0, 0));
        ui::TextSecondary("Highlighted = visible / open when the game starts.");
    }
    EndCard();
}

void LauncherApp::DrawSettingsCard()
{
    if (BeginCard("##general", "General", "gear")) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Bar hotkey");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
        if (ImGui::InputTextWithHint("##hotkey", "e.g. Strg+F12", &hotkey_text_)) {
            const auto parsed = keys::Parse(hotkey_text_);
            const bool has_main_key = parsed.valid() && std::ranges::any_of(parsed.keys, [](const keys::Key& k) { return !k.modifier; });
            hotkey_error_ = !parsed.valid() ? parsed.error : has_main_key ? "" : "Add a key besides the modifiers";
            if (hotkey_error_.empty()) {
                profile_.bar_hotkey = parsed.label;
                MarkDirty();
            }
        }
        if (!hotkey_error_.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ui::color::Error);
            ImGui::TextWrapped("%s", hotkey_error_.c_str());
            ImGui::PopStyleColor();
        }

        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("In-game UI size");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
        if (ImGui::SliderFloat("##scale", &profile_.ui_scale, 0.75f, 2.0f, "%.2fx")) MarkDirty();

        ImGui::PushID("labels");
        if (ui::ToggleSwitch("##s", &profile_.bar_labels)) MarkDirty();
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Show names under bar icons");
        ImGui::PopID();
        ImGui::PushID("autohide");
        if (ui::ToggleSwitch("##s", &profile_.bar_autohide)) MarkDirty();
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Hide bar after a click");
        ImGui::PopID();

        ImGui::Spacing();
        ui::TextSecondary("Settings: %s", text::Narrow(paths::SettingsDir().wstring()).c_str());
    }
    EndCard();
}

void LauncherApp::DrawToasts()
{
    const auto now = Clock::now();
    std::erase_if(toasts_, [&](const Toast& t) { return t.expires < now; });
    if (toasts_.empty()) return;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float s = Scale();
    float y = vp->WorkPos.y + vp->WorkSize.y - 16 * s;
    for (size_t i = toasts_.size(); i-- > 0;) {
        const auto& t = toasts_[i];
        ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, y), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
        ImGui::SetNextWindowBgAlpha(0.96f);
        ImGui::PushStyleColor(ImGuiCol_Border, t.color);
        ImGui::Begin(std::format("##toast{}", i).c_str(), nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
        ui::StatusDot(t.color, t.text.c_str());
        y -= ImGui::GetWindowHeight() + 6 * s;
        ImGui::End();
        ImGui::PopStyleColor();
    }
}

void LauncherApp::DrawPluginsPopup()
{
    const float s = Scale();
    if (open_plugins_) {
        open_plugins_ = false;
        gw_launcher_dir_ = FindGwLauncherDir();
        gw_launcher_files_ = GwLauncherPlugins(gw_launcher_dir_);
        ImGui::OpenPopup("Plugins##game");
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.5f), ImGuiCond_Always,
                            ImVec2(0.5f, 0.5f));
    // Height 0 = fit the content every frame, so the list grows after an import.
    ImGui::SetNextWindowSize(ImVec2(std::min(640.0f * s, vp->WorkSize.x - 40 * s), 0), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18 * s, 14 * s));
    const bool open = ImGui::BeginPopupModal("Plugins##game", nullptr, ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar();
    if (!open) return;

    ui::TextSecondary("GW Launcher plugins load automatically when you start Guild Wars with Play.");
    ui::TextSecondary("Texture mods (.tpf, .zip) are loaded by gMod.dll, .dll plugins directly.");
    ImGui::Spacing();

    // Import
    ImGui::PushFont(ui::GetFonts().bold, 0.0f);
    ImGui::TextUnformatted("Import");
    ImGui::PopFont();
    std::error_code ec;
    const bool have_gmod = std::filesystem::is_regular_file(GModDll(), ec);
    if (!gw_launcher_dir_.empty()) {
        std::vector<std::filesystem::path> offer = gw_launcher_files_;
        const auto launcher_gmod = gw_launcher_dir_ / L"gMod.dll";
        if (!have_gmod && std::filesystem::is_regular_file(launcher_gmod, ec)) offer.push_back(launcher_gmod);
        ui::TextSecondary("GW Launcher: %s", text::Narrow(gw_launcher_dir_.wstring()).c_str());
        const auto label = std::format("Import {} from GW Launcher", gw_launcher_files_.size());
        if (ui::PrimaryButton(label.c_str(), "import", ImVec2(0, 0), !offer.empty())) ImportPlugins(offer);
        if (ImGui::IsItemHovered()) {
            std::string list;
            for (const auto& f : offer) list += text::Narrow(f.filename().wstring()) + "\n";
            if (!list.empty()) ImGui::SetTooltip("%s", list.c_str());
        }
        ImGui::SameLine();
    }
    if (ui::SecondaryButton("Browse files...", "folder")) BrowsePluginFiles();
    ImGui::SameLine();
    if (ui::SecondaryButton("Open folder", "folder")) ShellExecuteW(nullptr, L"open", GamePluginsDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);

    ImGui::Spacing();
    ui::StatusDot(have_gmod ? ui::color::Success : ui::color::Warning,
                  have_gmod ? "gMod.dll ready" : "gMod.dll missing: import it (from GW Launcher or via Browse) to use texture mods");

    // Installed plugins
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    auto& list = profile_.launcher.game_plugins;
    ImGui::PushFont(ui::GetFonts().bold, 0.0f);
    ImGui::Text("Installed (%d)", static_cast<int>(list.size()));
    ImGui::PopFont();
    if (list.empty()) ui::TextSecondary("No plugins yet.");

    std::string remove;
    const float list_h = std::min(ImGui::GetFrameHeightWithSpacing() * static_cast<float>(std::max<size_t>(list.size(), 1)) + 8 * s,
                                  vp->WorkSize.y * 0.45f);
    if (!list.empty() && ImGui::BeginTable("##plugins", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_PadOuterX,
                                           ImVec2(0, list_h))) {
        ImGui::TableSetupColumn("on", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("info", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("Texture mod  ·  999.9 MB").x);
        ImGui::TableSetupColumn("del", ImGuiTableColumnFlags_WidthFixed);
        for (auto& p : list) {
            ImGui::PushID(p.file.c_str());
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            bool& on = profile_.modules[GamePluginId(p.file)].enabled;
            if (ui::ToggleSwitch("##on", &on, on ? "Loads when the game starts" : "Disabled")) MarkDirty();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            const auto path = GamePluginsDir() / text::Widen(p.file);
            const bool exists = std::filesystem::is_regular_file(path, ec);
            if (!exists) ImGui::PushStyleColor(ImGuiCol_Text, ui::color::Error);
            ImGui::TextUnformatted(p.file.c_str());
            if (!exists) ImGui::PopStyleColor();
            if (!exists && ImGui::IsItemHovered()) ImGui::SetTooltip("File missing: %s", text::Narrow(path.wstring()).c_str());
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            const auto size_mb = exists ? static_cast<double>(std::filesystem::file_size(path, ec)) / (1024.0 * 1024.0) : 0.0;
            ui::TextSecondary("%s  ·  %.1f MB", KindLabel(KindOf(path)), size_mb);
            ImGui::TableNextColumn();
            if (IsBundledGamePlugin(p.file)) {
                ui::IconButton("##del", "lock", ImGui::GetFrameHeight(), "Ships with GWR Tools: switch it off instead", false,
                               ui::color::TextMuted);
            }
            else if (ui::IconButton("##del", "trash", ImGui::GetFrameHeight(), "Remove (deletes the imported copy)")) {
                remove = p.file;
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (!remove.empty() && RemoveGamePlugin(profile_, remove)) {
        RefreshGamePluginTiles();
        MarkDirty();
        Notify(remove + " removed", ui::color::Info);
    }

    ImGui::Spacing();
    const float close_w = 110 * s;
    ImGui::SetCursorPosX(ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x - close_w);
    if (ui::SecondaryButton("Close", {}, ImVec2(close_w, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

int RunInjectCommand(DWORD pid, bool quiet)
{
    const auto dll = paths::InstallDir() / kCoreDllName;
    const auto clients = FindGameProcesses(kCoreDllName);
    std::vector<std::string> errors;
    int injected = 0;
    for (const auto& c : clients) {
        if ((pid != 0 && c.pid != pid) || c.injected) continue;
        const auto r = Inject(c.pid, dll);
        if (r.ok) ++injected;
        else errors.push_back(std::format("PID {}: {}", c.pid, r.message));
    }
    if (clients.empty()) errors.emplace_back("No Guild Wars client is running.");
    if (!errors.empty() && !quiet) {
        std::string text;
        for (const auto& e : errors) text += e + "\n";
        MessageBoxW(nullptr, text::Widen(text).c_str(), L"GWR Tools", MB_ICONWARNING | MB_OK);
    }
    return errors.empty() ? 0 : 1;
}

}
