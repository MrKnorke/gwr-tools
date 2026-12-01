#include <gwr/Log.h>

#include <Windows.h>

#include <chrono>
#include <cstdio>
#include <format>
#include <mutex>
#include <share.h>

namespace gwr::log {

namespace {
std::mutex g_mutex;
FILE* g_file = nullptr;

constexpr std::string_view LevelName(Level level)
{
    switch (level) {
    case Level::Debug: return "debug";
    case Level::Info: return "info ";
    case Level::Warn: return "warn ";
    case Level::Error: return "error";
    }
    return "?";
}
}

void Open(const std::filesystem::path& file)
{
    std::scoped_lock lock(g_mutex);
    if (g_file) return;
    // Binary mode: lines are already UTF-8 std::strings. A "ccs=UTF-8" stream expects
    // wchar_t writes and asserts (write.cpp: buffer_size % 2 == 0) on narrow fwrite.
    g_file = _wfsopen(file.c_str(), L"wb", _SH_DENYWR);
}

void Close()
{
    std::scoped_lock lock(g_mutex);
    if (g_file) fclose(g_file);
    g_file = nullptr;
}

void Write(Level level, std::string_view message)
{
    SYSTEMTIME t{};
    GetLocalTime(&t);
    const auto line = std::format("{:02}:{:02}:{:02}.{:03} [{}] {}\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds,
                                  LevelName(level), message);
    OutputDebugStringA(line.c_str());
    std::scoped_lock lock(g_mutex);
    if (!g_file) return;
    fwrite(line.data(), 1, line.size(), g_file);
    fflush(g_file);
}

}
