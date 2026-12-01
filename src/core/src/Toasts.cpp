#include "Toasts.h"

#include <gwr/ui/Theme.h>
#include <gwr/ui/Widgets.h>

#include <imgui.h>

#include <chrono>
#include <deque>
#include <format>
#include <mutex>

namespace gwr::core::toasts {

namespace {
using Clock = std::chrono::steady_clock;

struct Toast {
    sdk::LogLevel level;
    std::string text;
    Clock::time_point expires;
};

std::mutex g_mutex;
std::deque<Toast> g_toasts;

ImU32 LevelColor(sdk::LogLevel level)
{
    switch (level) {
    case sdk::LogLevel::Error: return ui::color::Error;
    case sdk::LogLevel::Warn: return ui::color::Warning;
    case sdk::LogLevel::Info: return ui::color::Accent;
    case sdk::LogLevel::Debug: return ui::color::TextSecondary;
    }
    return ui::color::TextSecondary;
}
}

void Push(sdk::LogLevel level, std::string text)
{
    std::scoped_lock lock(g_mutex);
    if (!g_toasts.empty() && g_toasts.back().text == text) {
        g_toasts.back().expires = Clock::now() + std::chrono::seconds(4);
        return;
    }
    g_toasts.push_back({level, std::move(text), Clock::now() + std::chrono::seconds(4)});
    while (g_toasts.size() > 4) g_toasts.pop_front();
}

void Draw(float top_offset)
{
    std::scoped_lock lock(g_mutex);
    const auto now = Clock::now();
    std::erase_if(g_toasts, [&](const Toast& t) { return t.expires < now; });
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    float y = vp->Pos.y + top_offset;
    for (size_t i = 0; i < g_toasts.size(); ++i) {
        const auto& t = g_toasts[i];
        ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, y), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
        ImGui::SetNextWindowBgAlpha(0.95f);
        ImGui::PushStyleColor(ImGuiCol_Border, LevelColor(t.level));
        ImGui::Begin(std::format("##gwr_toast{}", i).c_str(), nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs);
        ui::StatusDot(LevelColor(t.level), t.text.c_str());
        y += ImGui::GetWindowHeight() + 6.0f;
        ImGui::End();
        ImGui::PopStyleColor();
    }
}

}
