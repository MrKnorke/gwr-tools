#include "GamePlugins.h"

#include <gwr/Json.h>
#include <gwr/Log.h>
#include <gwr/Paths.h>
#include <gwr/TextUtil.h>

#include <ShlObj.h>

#include <algorithm>
#include <format>

namespace gwr::launcher {

namespace {

bool IsGMod(const std::filesystem::path& file)
{
    return _wcsicmp(file.filename().c_str(), L"gMod.dll") == 0;
}

std::string LastErrorText()
{
    const DWORD code = GetLastError();
    wchar_t* buffer = nullptr;
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, code, 0,
                   reinterpret_cast<LPWSTR>(&buffer), 0, nullptr);
    std::string text = buffer ? text::Narrow(buffer) : std::string{};
    if (buffer) LocalFree(buffer);
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == '.')) text.pop_back();
    return std::format("{} ({})", text, code);
}

}

std::string GamePluginId(const std::string& file)
{
    return "gamemod." + text::ToLowerAscii(file);
}

bool IsGamePluginEnabled(const Profile& profile, const std::string& file)
{
    return profile.IsEnabled(GamePluginId(file));
}

std::vector<ModuleInfo> GamePluginModules(const Profile& profile)
{
    std::vector<ModuleInfo> result;
    std::error_code ec;
    for (const auto& p : profile.launcher.game_plugins) {
        const auto path = GamePluginsDir() / text::Widen(p.file);
        const auto kind = KindOf(path);
        ModuleInfo m;
        m.id = GamePluginId(p.file);
        m.name = text::Narrow(path.stem().wstring());
        m.icon = kind == GamePluginKind::Texture ? "image" : "puzzle";
        m.category = Category::Plugin;
        m.builtin = false;
        m.game_mod = true;
        m.default_enabled = true;
        m.author = IsBundledGamePlugin(p.file) ? "Bundled with GWR Tools" : "GW Launcher plugin";
        m.dll = path;
        m.version = KindLabel(kind);  // shown as "Plugin · Texture mod"
        const auto bytes = std::filesystem::file_size(path, ec);
        const auto size = ec ? std::string{} : std::format(" ({:.1f} MB)", static_cast<double>(bytes) / (1024.0 * 1024.0));
        m.description = kind == GamePluginKind::Texture
                            ? std::format("Texture mod {}{}, loaded through gMod.dll when Guild Wars is started with Play.", p.file, size)
                            : std::format("{}{}, loaded into Guild Wars when it is started with Play.", p.file, size);
        m.tags = {kind == GamePluginKind::Texture ? "texture" : "dll", "gwlauncher"};
        result.push_back(std::move(m));
    }
    return result;
}

GamePluginKind KindOf(const std::filesystem::path& file)
{
    const auto ext = text::ToLowerAscii(text::Narrow(file.extension().wstring()));
    if (ext == ".tpf" || ext == ".zip") return GamePluginKind::Texture;
    if (ext == ".dll") return GamePluginKind::Dll;
    return GamePluginKind::Unknown;
}

const char* KindLabel(GamePluginKind kind)
{
    switch (kind) {
    case GamePluginKind::Texture: return "Texture mod";
    case GamePluginKind::Dll: return "DLL";
    default: return "Unsupported";
    }
}

std::filesystem::path GamePluginsDir()
{
    const auto dir = paths::SettingsDir() / L"game-plugins";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir;
}

std::filesystem::path GModDll()
{
    return GamePluginsDir() / L"gMod.dll";
}

std::filesystem::path FindGwLauncherDir()
{
    PWSTR docs = nullptr;
    std::filesystem::path dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs))) {
        dir = std::filesystem::path(docs) / L"GW Launcher";
        CoTaskMemFree(docs);
    }
    std::error_code ec;
    return !dir.empty() && std::filesystem::is_directory(dir, ec) ? dir : std::filesystem::path{};
}

std::vector<std::filesystem::path> GwLauncherPlugins(const std::filesystem::path& gw_launcher_dir)
{
    std::vector<std::filesystem::path> files;
    if (gw_launcher_dir.empty()) return files;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(gw_launcher_dir / L"plugin", ec)) {
        if (entry.is_regular_file(ec) && KindOf(entry.path()) != GamePluginKind::Unknown) files.push_back(entry.path());
    }
    std::ranges::sort(files);
    return files;
}

ImportReport ImportGamePlugins(const std::vector<std::filesystem::path>& files, Profile& profile)
{
    ImportReport report;
    const auto dir = GamePluginsDir();
    auto& list = profile.launcher.game_plugins;
    for (const auto& src : files) {
        const auto name = text::Narrow(src.filename().wstring());
        if (KindOf(src) == GamePluginKind::Unknown) {
            report.errors.push_back(name + ": only .tpf, .zip and .dll files are supported");
            continue;
        }
        const auto dest = IsGMod(src) ? GModDll() : dir / src.filename();
        std::error_code ec;
        if (!std::filesystem::equivalent(src, dest, ec)) {
            std::filesystem::copy_file(src, dest, std::filesystem::copy_options::overwrite_existing, ec);
            if (ec) {
                report.errors.push_back(std::format("{}: {}", name, ec.message()));
                continue;
            }
        }
        if (IsGMod(src)) {
            report.gmod_imported = true;
            continue;
        }
        const auto it = std::ranges::find_if(list, [&](const GamePlugin& p) { return _stricmp(p.file.c_str(), name.c_str()) == 0; });
        if (it != list.end()) {
            ++report.replaced;
        }
        else {
            list.push_back({name});
            profile.modules[GamePluginId(name)].enabled = true;
            ++report.imported;
        }
    }
    return report;
}

std::filesystem::path BundledGamePluginsDir()
{
    return paths::InstallDir() / L"game-plugins";
}

bool IsBundledGamePlugin(const std::string& file)
{
    std::error_code ec;
    return std::filesystem::is_regular_file(BundledGamePluginsDir() / text::Widen(file), ec);
}

namespace {

constexpr std::string_view kExtensionSuffix = " - GWR Extension";

// "Minimalus UI v2.1 - GWR Extension.zip" -> "Minimalus UI v2.1"; empty for other files.
std::string ExtensionBase(const std::string& file)
{
    const auto stem = text::Narrow(std::filesystem::path(text::Widen(file)).stem().wstring());
    if (stem.size() <= kExtensionSuffix.size() || !stem.ends_with(kExtensionSuffix)) return {};
    return stem.substr(0, stem.size() - kExtensionSuffix.size());
}

std::string StemOf(const std::string& file)
{
    return text::Narrow(std::filesystem::path(text::Widen(file)).stem().wstring());
}

// Copies src over dest when dest is missing or differs in size or time stamp.
bool CopyIfChanged(const std::filesystem::path& src, const std::filesystem::path& dest)
{
    std::error_code ec;
    if (std::filesystem::is_regular_file(dest, ec) && std::filesystem::file_size(src, ec) == std::filesystem::file_size(dest, ec) &&
        std::filesystem::last_write_time(src, ec) == std::filesystem::last_write_time(dest, ec))
        return true;
    std::filesystem::copy_file(src, dest, std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) log::Warn("bundled game plugin {}: {}", text::Narrow(src.filename().wstring()), ec.message());
    return !ec;
}

}

bool SyncBundledGamePlugins(Profile& profile)
{
    const auto bundled_dir = BundledGamePluginsDir();
    std::error_code ec;
    if (!std::filesystem::is_directory(bundled_dir, ec)) return false;
    const auto dir = GamePluginsDir();
    auto& list = profile.launcher.game_plugins;
    bool changed = false;
    std::vector<std::string> added;

    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::directory_iterator(bundled_dir, ec)) {
        if (entry.is_regular_file(ec)) files.push_back(entry.path());
    }
    std::ranges::sort(files);
    for (const auto& src : files) {
        if (IsGMod(src)) {
            CopyIfChanged(src, GModDll());
            continue;
        }
        if (KindOf(src) == GamePluginKind::Unknown || !CopyIfChanged(src, dir / src.filename())) continue;
        const auto name = text::Narrow(src.filename().wstring());
        const auto it = std::ranges::find_if(list, [&](const GamePlugin& p) { return _stricmp(p.file.c_str(), name.c_str()) == 0; });
        if (it != list.end()) continue;
        list.push_back({name});
        profile.modules[GamePluginId(name)].enabled = false;
        added.push_back(name);
        changed = true;
    }

    // An extension pack overrides textures of its base pack: gMod keeps the first pack that
    // supplies a hash, so the extension goes right in front of the base pack and follows its state.
    for (size_t i = 0; i < list.size(); ++i) {
        const auto base = ExtensionBase(list[i].file);
        if (base.empty()) continue;
        const auto b = std::ranges::find_if(list, [&](const GamePlugin& p) { return _stricmp(StemOf(p.file).c_str(), base.c_str()) == 0; });
        if (b == list.end()) continue;
        const auto base_index = static_cast<size_t>(b - list.begin());
        if (std::ranges::contains(added, list[i].file) && IsGamePluginEnabled(profile, b->file))
            profile.modules[GamePluginId(list[i].file)].enabled = true;
        if (base_index < i) {
            auto ext = list[i];
            list.erase(list.begin() + static_cast<std::ptrdiff_t>(i));
            list.insert(list.begin() + static_cast<std::ptrdiff_t>(base_index), std::move(ext));
            changed = true;
        }
    }
    return changed;
}

bool RemoveGamePlugin(Profile& profile, const std::string& file)
{
    if (IsBundledGamePlugin(file)) return false;
    auto& list = profile.launcher.game_plugins;
    const auto it = std::ranges::find(list, file, &GamePlugin::file);
    if (it == list.end()) return false;
    std::error_code ec;
    std::filesystem::remove(GamePluginsDir() / text::Widen(file), ec);
    list.erase(it);
    profile.modules.erase(GamePluginId(file));
    return true;
}

InjectResult LaunchGameWithPlugins(const std::filesystem::path& gw_exe, const Profile& profile)
{
    const auto dir = GamePluginsDir();
    std::vector<std::filesystem::path> textures;
    std::vector<std::filesystem::path> dlls;
    std::vector<std::string> missing;
    std::error_code ec;
    for (const auto& p : profile.launcher.game_plugins) {
        if (!IsGamePluginEnabled(profile, p.file)) continue;
        const auto file = dir / text::Widen(p.file);
        if (!std::filesystem::is_regular_file(file, ec)) {
            missing.push_back(p.file);
            continue;
        }
        (KindOf(file) == GamePluginKind::Dll ? dlls : textures).push_back(file);
    }
    const bool have_gmod = std::filesystem::is_regular_file(GModDll(), ec);

    // gMod reads modlist.txt from its own folder: one texture mod path per line, in load order.
    if (!textures.empty() && have_gmod) {
        std::string modlist;
        for (const auto& t : textures) modlist += text::Narrow(t.wstring()) + "\r\n";
        if (!json::WriteTextFileAtomic(dir / L"modlist.txt", modlist)) return {false, "Could not write modlist.txt"};
    }

    // Gw.exe expects its Gw.dat next to the working directory.
    std::wstring command = L"\"" + gw_exe.wstring() + L"\"";
    STARTUPINFOW si{.cb = sizeof(si)};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(gw_exe.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr,
                        gw_exe.parent_path().c_str(), &si, &pi)) {
        if (GetLastError() == ERROR_ELEVATION_REQUIRED)
            return {false, "Guild Wars requires administrator rights; start GWR Tools as administrator too."};
        return {false, "Could not start Guild Wars: " + LastErrorText()};
    }

    std::vector<std::string> failed;
    int loaded = 0;
    auto load = [&](const std::filesystem::path& dll) {
        const auto r = InjectInto(pi.hProcess, dll);
        if (r.ok) ++loaded;
        else failed.push_back(r.message);
        log::Info("game plugin {}: {}", text::Narrow(dll.filename().wstring()), r.ok ? std::string("loaded") : r.message);
    };
    if (!textures.empty() && have_gmod) load(GModDll());
    for (const auto& d : dlls) load(d);

    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    std::string message = "Guild Wars started";
    if (!textures.empty() && have_gmod) message += std::format(", {} texture mod{}", textures.size(), textures.size() == 1 ? "" : "s");
    if (!dlls.empty()) message += std::format(", {} dll plugin{}", dlls.size(), dlls.size() == 1 ? "" : "s");
    if (!textures.empty() && !have_gmod) failed.emplace_back("texture mods skipped: gMod.dll is missing (import it in Plugins)");
    if (!missing.empty()) failed.push_back(std::format("{} plugin file(s) missing", missing.size()));
    for (const auto& f : failed) message += "; " + f;
    return {failed.empty(), message};
}

}
