// In the spirit of GWToolbox++ AccountInventoryWindow (MIT): remembers what each of your
// characters carries (bags, equipment pack, equipped items, storage) and lets you search
// all of them at once. Snapshots are taken in outposts and saved with the module settings.
#include "BuiltinModules.h"
#include "game/GameText.h"

#include <gwr/TextUtil.h>
#include <gwr/sdk/ModuleBase.h>
#include <gwr/ui/Theme.h>
#include <gwr/ui/Widgets.h>

#include <GWCA/Constants/Constants.h>
#include <GWCA/GameEntities/Item.h>
#include <GWCA/Managers/ItemMgr.h>
#include <GWCA/Managers/MapMgr.h>
#include <GWCA/Managers/PlayerMgr.h>

#include <imgui.h>

#include <chrono>
#include <ctime>
#include <format>
#include <map>

namespace gwr::core {

inline namespace accountinventory_impl {

using Bag = GW::Constants::Bag;

struct StoredItem {
    std::string name;
    uint32_t model_id = 0;
    uint32_t quantity = 1;
    std::string place;  // Bags, Equipped, Storage, Materials
};

struct CharacterInventory {
    int64_t updated = 0;
    std::vector<StoredItem> items;
};

struct AccountInventorySettings {
    std::map<std::string, CharacterInventory> characters;
    std::vector<StoredItem> storage;  // shared Xunlai storage (account wide)
    int64_t storage_updated = 0;
};

const char* PlaceOf(size_t bag)
{
    if (bag >= static_cast<size_t>(Bag::Backpack) && bag <= static_cast<size_t>(Bag::Equipment_Pack)) return "Bags";
    if (bag == static_cast<size_t>(Bag::Equipped_Items)) return "Equipped";
    if (bag == static_cast<size_t>(Bag::Material_Storage)) return "Materials";
    return "Storage";
}

class AccountInventory final : public sdk::ModuleBase<AccountInventorySettings> {
public:
    AccountInventory() : ModuleBase("account_inventory") {}

    void __cdecl Update(float) override
    {
        const auto now = std::chrono::steady_clock::now();
        if (now < next_scan_) return;
        next_scan_ = now + std::chrono::seconds(10);
        if (GW::Map::GetInstanceType() != GW::Constants::InstanceType::Outpost) return;
        Scan();
    }

    void __cdecl Draw(bool* visible) override
    {
        if (!*visible) return;
        ImGui::SetNextWindowSize(ImVec2(620, 440), ImGuiCond_FirstUseEver);
        if (!ImGui::Begin("Account Inventory##gwr", visible)) {
            ImGui::End();
            return;
        }
        ui::SearchBox("##ai", &filter_, "Search all characters and storage...", ImGui::GetContentRegionAvail().x - 110);
        ImGui::SameLine();
        if (ImGui::Button("Scan now")) Scan();
        ui::TextSecondary("%zu characters known. Visit an outpost with each character to add it; storage is read when you can access Xunlai.",
                          settings_.characters.size());
        if (ImGui::BeginTable("##items", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Item");
            ImGui::TableSetupColumn("Qty", ImGuiTableColumnFlags_WidthFixed, 45);
            ImGui::TableSetupColumn("Where");
            ImGui::TableSetupColumn("Character");
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableHeadersRow();
            const auto f = text::ToLowerAscii(filter_);
            auto row = [&](const StoredItem& it, const std::string& who) {
                if (!f.empty() && text::ToLowerAscii(it.name).find(f) == std::string::npos && text::ToLowerAscii(who).find(f) == std::string::npos) return;
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(it.name.empty() ? std::format("Item {}", it.model_id).c_str() : it.name.c_str());
                ImGui::TableNextColumn();
                ImGui::Text("%u", it.quantity);
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(it.place.c_str());
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(who.c_str());
            };
            for (const auto& it : settings_.storage) row(it, "(Storage)");
            for (const auto& [who, inv] : settings_.characters) {
                for (const auto& it : inv.items) row(it, who);
            }
            ImGui::EndTable();
        }
        ImGui::End();
    }

    void __cdecl DrawSettings() override
    {
        std::string remove;
        for (const auto& [who, inv] : settings_.characters) {
            ImGui::PushID(who.c_str());
            std::tm tm{};
            const std::time_t t = inv.updated;
            localtime_s(&tm, &t);
            ImGui::Text("%s: %zu items, %02d.%02d. %02d:%02d", who.c_str(), inv.items.size(), tm.tm_mday, tm.tm_mon + 1, tm.tm_hour, tm.tm_min);
            ImGui::SameLine();
            if (ImGui::SmallButton("Forget")) remove = who;
            ImGui::PopID();
        }
        if (!remove.empty()) {
            settings_.characters.erase(remove);
            RequestSave();
        }
    }

private:
    void Scan()
    {
        const wchar_t* me = GW::PlayerMgr::GetPlayerName();
        GW::Bag** bags = GW::Items::GetBagArray();
        if (!me || !*me || !bags) return;
        const auto who = text::Narrow(me);
        bool names_ready = true;
        auto collect = [&](size_t from, size_t to, std::vector<StoredItem>& out) {
            for (size_t b = from; b <= to; ++b) {
                if (!bags[b] || !bags[b]->items.valid()) continue;
                for (const GW::Item* item : bags[b]->items) {
                    if (!item) continue;
                    StoredItem s{{}, item->model_id, item->quantity, PlaceOf(b)};
                    if (item->single_item_name) {
                        s.name = game_text::Decode(item->single_item_name);
                        if (s.name.empty() || s.name == " ") names_ready = false;
                    }
                    out.push_back(std::move(s));
                }
            }
        };
        std::vector<StoredItem> mine;
        collect(static_cast<size_t>(Bag::Backpack), static_cast<size_t>(Bag::Equipment_Pack), mine);
        collect(static_cast<size_t>(Bag::Equipped_Items), static_cast<size_t>(Bag::Equipped_Items), mine);
        std::vector<StoredItem> storage;
        const bool storage_ok = GW::Items::CanAccessXunlaiChest();
        if (storage_ok) collect(static_cast<size_t>(Bag::Material_Storage), static_cast<size_t>(Bag::Storage_14), storage);
        if (!names_ready) {
            next_scan_ = std::chrono::steady_clock::now() + std::chrono::seconds(1);  // names are still being decoded
            return;
        }
        const auto now = static_cast<int64_t>(std::time(nullptr));
        settings_.characters[who] = {now, std::move(mine)};
        if (storage_ok && !storage.empty()) {
            settings_.storage = std::move(storage);
            settings_.storage_updated = now;
        }
        RequestSave();
    }

    std::string filter_;
    std::chrono::steady_clock::time_point next_scan_{};
};

}

sdk::IModule* CreateAccountInventory()
{
    return new AccountInventory();
}

}
