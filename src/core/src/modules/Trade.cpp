// Port of GWToolbox++ TradeWindow (MIT): live Kamadan (or Ascalon) trade chat from
// kamadan.gwtoolbox.com, searchable, with alerts for your keywords. /trade <text> searches.
#include "BuiltinModules.h"
#include "game/TradeProtocol.h"
#include "game/WebSocket.h"

#include <gwr/TextUtil.h>
#include <gwr/sdk/ModuleBase.h>
#include <gwr/ui/Theme.h>
#include <gwr/ui/Widgets.h>

#include <GWCA/Managers/ChatMgr.h>

#include <glaze/glaze.hpp>
#include <imgui.h>
#include <imgui_stdlib.h>
#include <shellapi.h>

#include <chrono>
#include <ctime>
#include <deque>
#include <format>
#include <sstream>

namespace gwr::core {

inline namespace trade_impl {

using protocol::ParseTradeTime;

struct Message {
    std::time_t time;
    std::string sender;
    std::string text;
};

struct TradeSettings {
    bool ascalon = false;
    bool alerts = false;
    std::string alert_words = "wts ecto, wtb";
    int max_messages = 300;
};

std::vector<std::string> Words(const std::string& text)
{
    std::vector<std::string> out;
    std::stringstream ss(text);
    std::string w;
    while (std::getline(ss, w, ',')) {
        w = text::ToLowerAscii(text::Trim(w));
        if (!w.empty()) out.push_back(w);
    }
    return out;
}

bool MatchesAll(const std::string& text, const std::string& query)
{
    const auto lower = text::ToLowerAscii(text);
    std::stringstream ss(text::ToLowerAscii(query));
    std::string w;
    while (ss >> w) {
        if (lower.find(w) == std::string::npos) return false;
    }
    return true;
}

class Trade;
Trade* g_trade = nullptr;

class Trade final : public sdk::ModuleBase<TradeSettings> {
public:
    Trade() : ModuleBase("trade") {}

    void __cdecl Initialize() override
    {
        g_trade = this;
        GW::Chat::CreateCommand(&chat_entry_, L"trade", [](GW::HookStatus*, const wchar_t*, int argc, const LPWSTR* argv) {
            std::wstring q;
            for (int i = 1; i < argc; ++i) q += (q.empty() ? L"" : L" ") + std::wstring(argv[i]);
            if (g_trade) g_trade->Search(text::Narrow(q), true);
        });
    }

    void __cdecl Terminate() override
    {
        GW::Chat::DeleteCommand(&chat_entry_);
        ws_.Close();
        g_trade = nullptr;
    }

    void __cdecl Update(float) override
    {
        const bool want = visible_ || settings_.alerts || !pending_query_.empty();
        const auto now = std::chrono::steady_clock::now();
        const auto state = ws_.GetState();
        if (want && (state == WebSocket::State::Closed || state == WebSocket::State::Failed) && now >= next_connect_) {
            next_connect_ = now + std::chrono::seconds(30);
            ws_.Connect(settings_.ascalon ? L"wss://ascalon.gwtoolbox.com" : L"wss://kamadan.gwtoolbox.com");
            sent_query_ = false;
        }
        if (!want && state == WebSocket::State::Open) ws_.Close();
        if (state != WebSocket::State::Open) return;
        if (!sent_query_ && !pending_query_.empty()) {
            ws_.Send(glz::write_json(protocol::TradeSearch{pending_query_}).value_or(""));
            sent_query_ = true;
        }
        std::string raw;
        while (ws_.Poll(&raw)) Handle(raw);
    }

    void __cdecl Draw(bool* visible) override
    {
        visible_ = *visible;
        if (!*visible) return;
        ImGui::SetNextWindowSize(ImVec2(640, 420), ImGuiCond_FirstUseEver);
        if (!ImGui::Begin("Trade##gwr", visible)) {
            ImGui::End();
            return;
        }
        const auto state = ws_.GetState();
        const ImU32 dot = state == WebSocket::State::Open ? ui::color::Success : state == WebSocket::State::Connecting ? ui::color::Warning : ui::color::Error;
        ui::StatusDot(dot, settings_.ascalon ? "Ascalon trade chat" : "Kamadan trade chat");
        ImGui::SameLine();
        if (state == WebSocket::State::Failed) ImGui::TextDisabled("(%s, retrying)", ws_.Error().c_str());
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 150);
        if (ImGui::InputTextWithHint("##q", "Search trade chat, Enter to search", &search_, ImGuiInputTextFlags_EnterReturnsTrue)) Search(search_, false);
        ImGui::SameLine();
        if (ImGui::Button("Search")) Search(search_, false);
        ImGui::SameLine();
        if (ImGui::Button("Live")) {
            search_.clear();
            active_query_.clear();
            messages_.clear();
        }
        if (!active_query_.empty()) ImGui::TextDisabled("Results for \"%s\" (live messages that match are added)", active_query_.c_str());

        if (ImGui::BeginTable("##msgs", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_Resizable)) {
            ImGui::TableSetupColumn("Time", ImGuiTableColumnFlags_WidthFixed, 70);
            ImGui::TableSetupColumn("Player", ImGuiTableColumnFlags_WidthFixed, 140);
            ImGui::TableSetupColumn("Message");
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableHeadersRow();
            for (size_t i = 0; i < messages_.size(); ++i) {
                const auto& m = messages_[i];
                ImGui::PushID(static_cast<int>(i));
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                std::tm tm{};
                localtime_s(&tm, &m.time);
                ImGui::TextDisabled("%02d:%02d", tm.tm_hour, tm.tm_min);
                ImGui::TableNextColumn();
                if (ImGui::Selectable(m.sender.c_str())) ImGui::SetClipboardText(m.sender.c_str());
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Click to copy the name (for /w)");
                ImGui::TableNextColumn();
                ImGui::TextWrapped("%s", m.text.c_str());
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        ImGui::End();
    }

    void __cdecl DrawSettings() override
    {
        bool c = false;
        int server = settings_.ascalon ? 1 : 0;
        if (ImGui::RadioButton("Kamadan", &server, 0) || ImGui::RadioButton("Ascalon (pre-Searing)", &server, 1)) {
            settings_.ascalon = server == 1;
            ws_.Close();
            messages_.clear();
            c = true;
        }
        c |= ui::CheckboxHelp("Alerts in your chat", &settings_.alerts, "Writes matching trade messages into your game chat, even when the window is closed.");
        c |= ImGui::InputTextWithHint("Alert words", "comma separated, e.g. wts ecto, wtb tome", &settings_.alert_words);
        c |= ImGui::SliderInt("Messages kept", &settings_.max_messages, 50, 1000);
        if (ImGui::SmallButton("Open kamadan.gwtoolbox.com")) ShellExecuteW(nullptr, L"open", L"https://kamadan.gwtoolbox.com", nullptr, nullptr, SW_SHOWNORMAL);
        ImGui::TextDisabled("/trade <text> searches and prints the newest matches in your chat.");
        if (c) RequestSave();
    }

    void Search(const std::string& query, bool print)
    {
        pending_query_ = std::string(text::Trim(query));
        active_query_ = pending_query_;
        print_results_ = print;
        sent_query_ = false;
        if (pending_query_.empty()) messages_.clear();
    }

private:
    void Handle(const std::string& raw)
    {
        protocol::TradeEnvelope e;
        if (glz::read<protocol::kOpts>(e, raw)) return;
        if (!e.query.empty()) {
            if (e.query != pending_query_) return;
            pending_query_.clear();
            messages_.clear();
            for (const auto& r : e.results) Add({static_cast<std::time_t>(ParseTradeTime(r.t.str) / 1000), r.s, r.m}, false);
            std::ranges::reverse(messages_);
            if (print_results_) {
                if (e.results.empty()) Chat("No trade results for " + e.query, "");
                for (size_t i = 0; i < e.results.size() && i < 10; ++i) Chat(e.results[i].m, e.results[i].s);
                print_results_ = false;
            }
            return;
        }
        if (e.s.empty() || e.m.empty()) return;
        const Message m{static_cast<std::time_t>(ParseTradeTime(e.t.str) / 1000), e.s, e.m};
        if (active_query_.empty() || MatchesAll(m.text, active_query_)) Add(m, true);
        if (settings_.alerts) {
            const auto lower = text::ToLowerAscii(m.text);
            for (const auto& w : Words(settings_.alert_words)) {
                if (MatchesAll(lower, w)) {
                    Chat(m.text, m.sender);
                    break;
                }
            }
        }
    }

    void Add(Message m, bool front)
    {
        if (front) messages_.push_front(std::move(m));
        else messages_.push_back(std::move(m));
        while (messages_.size() > static_cast<size_t>(std::max(50, settings_.max_messages))) messages_.pop_back();
    }

    static void Chat(const std::string& text, const std::string& sender)
    {
        const auto t = text::Widen(text);
        GW::Chat::WriteChat(GW::Chat::CHANNEL_TRADE, t.c_str(), sender.empty() ? L"GWR Tools" : text::Widen(sender).c_str());
    }

    GW::HookEntry chat_entry_;
    WebSocket ws_;
    std::deque<Message> messages_;
    std::string search_;
    std::string pending_query_;
    std::string active_query_;
    bool sent_query_ = false;
    bool print_results_ = false;
    bool visible_ = false;
    std::chrono::steady_clock::time_point next_connect_{};
};

}

sdk::IModule* CreateTrade()
{
    return new Trade();
}

}
