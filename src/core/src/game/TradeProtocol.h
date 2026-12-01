#pragma once

#include <glaze/glaze.hpp>

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Wire formats of kamadan.gwtoolbox.com (trade chat, trader quotes) and gwmarket.net
// (socket.io events), as used by GWToolbox++ (MIT). Verified against the live services.
namespace gwr::protocol {

inline constexpr glz::opts kOpts{.error_on_unknown_keys = false};

// --- kamadan.gwtoolbox.com websocket
struct TradeRaw {
    std::string s;     // sender
    std::string m;     // message
    glz::raw_json t;   // ms since epoch, string in search results, number in live messages
};

struct TradeEnvelope {
    std::string query;
    uint32_t num_results = 0;
    std::vector<TradeRaw> results;
    std::string s;
    std::string m;
    glz::raw_json t;
};

struct TradeSearch {
    std::string query;
};

inline uint64_t ParseTradeTime(std::string_view raw)
{
    std::string s(raw);
    std::erase(s, '"');
    return std::strtoull(s.c_str(), nullptr, 10);
}

// --- gwmarket.net socket.io
struct MarketAvailability {
    int sellWeek = 0;
    int buyWeek = 0;
    int sellDay = 0;
    int buyDay = 0;
};

struct MarketPrice {
    int type = 0;  // 0 plat, 1 ecto, 2 zkeys, 3 arms
    double price = 0;
    std::optional<double> unit;
};

struct MarketOrder {
    std::string name;
    int orderType = 0;  // 0 sell, 1 buy
    std::vector<MarketPrice> prices;
    int quantity = 0;
    std::string description;
    std::string player;
    uint64_t lastRefresh = 0;
};

// Splits a socket.io event frame "42[\"Event\", data, ...]" into the event name and its first argument.
inline bool ParseSocketIoEvent(std::string_view frame, std::string* event, std::string* data)
{
    if (!frame.starts_with("42")) return false;
    std::vector<glz::raw_json> parts;
    if (glz::read<kOpts>(parts, frame.substr(2)) || parts.empty()) return false;
    if (glz::read<kOpts>(*event, parts[0].str)) return false;
    *data = parts.size() > 1 ? parts[1].str : std::string{};
    return true;
}

}
