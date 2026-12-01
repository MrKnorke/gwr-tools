#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Extracts the interesting parts of a Guild Wars Wiki page (what GWToolbox's Target Info
// shows) with plain string scanning: std::regex recurses on large HTML under MSVC.
namespace gwr::wiki {

// One line of a list section: the linked page ("Crippling Slash") and the rest of the
// line ("(elite)", "(unique)", "x2"), empty if there is none.
struct Entry {
    std::string name;
    std::string detail;

    bool operator==(const Entry&) const = default;
};

struct Page {
    std::vector<std::pair<std::string, std::string>> infobox;
    std::vector<Entry> skills_used;
    std::vector<Entry> skills_offered;
    std::vector<Entry> items_dropped;
    std::vector<std::pair<std::string, std::string>> armor;
    std::vector<std::string> notes;

    [[nodiscard]] bool Empty() const
    {
        return infobox.empty() && skills_used.empty() && skills_offered.empty() && items_dropped.empty() && armor.empty() && notes.empty();
    }
};

Page Parse(std::string_view html);

std::string StripTags(std::string_view html);
std::string DecodeEntities(std::string text);
// HTML between the headline with this id and the next <h2>, empty if missing.
std::string_view Section(std::string_view html, std::string_view headline_id);
// title="..." of every <a> link, in order, without duplicates and namespace links (File:, Category:).
std::vector<std::string> LinkTitles(std::string_view html);
// Text of every <li> element.
std::vector<std::string> ListItems(std::string_view html);
// Every <li> as its first link plus the remaining text; plain links if the section has no list.
std::vector<Entry> ListEntries(std::string_view html);

}
