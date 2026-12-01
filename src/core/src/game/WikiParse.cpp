#include "WikiParse.h"

#include <algorithm>
#include <cctype>

namespace gwr::wiki {

namespace {

std::string Trim(std::string s)
{
    const auto not_space = [](unsigned char c) { return !std::isspace(c); };
    s.erase(s.begin(), std::ranges::find_if(s, not_space));
    s.erase(std::find_if(s.rbegin(), s.rend(), not_space).base(), s.end());
    std::string out;
    bool space = false;
    for (const char c : s) {
        if (std::isspace(static_cast<unsigned char>(c))) {
            space = true;
            continue;
        }
        if (space && !out.empty()) out += ' ';
        space = false;
        out += c;
    }
    return out;
}

std::string Clean(std::string_view html)
{
    // Tags become spaces; undo the ones that end up inside brackets: "( elite )" -> "(elite)".
    std::string s = Trim(DecodeEntities(StripTags(html)));
    for (size_t pos = 0; (pos = s.find("( ", pos)) != std::string::npos;) s.erase(pos + 1, 1);
    for (size_t pos = 0; (pos = s.find(" )", pos)) != std::string::npos;) s.erase(pos, 1);
    return s;
}

// Content between the first <tag ...> at or after `from` and its closing </tag>.
std::string_view Element(std::string_view html, std::string_view tag, size_t from, size_t* end_out)
{
    const auto open = html.find("<" + std::string(tag), from);
    if (open == std::string_view::npos) return {};
    const auto content = html.find('>', open);
    if (content == std::string_view::npos) return {};
    const auto close = html.find("</" + std::string(tag) + ">", content);
    if (close == std::string_view::npos) return {};
    if (end_out) *end_out = close + tag.size() + 3;
    return html.substr(content + 1, close - content - 1);
}

void AddUnique(std::vector<std::string>& list, std::string value)
{
    if (!value.empty() && std::ranges::find(list, value) == list.end()) list.push_back(std::move(value));
}

}

std::string StripTags(std::string_view html)
{
    std::string out;
    out.reserve(html.size());
    bool in_tag = false;
    for (const char c : html) {
        if (c == '<') in_tag = true;
        else if (c == '>') {
            in_tag = false;
            out += ' ';
        }
        else if (!in_tag) out += c;
    }
    return out;
}

std::string DecodeEntities(std::string text)
{
    static constexpr std::pair<std::string_view, std::string_view> entities[] = {
        {"&nbsp;", " "}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&apos;", "'"}, {"&#39;", "'"}, {"&#160;", " "}, {"&amp;", "&"}};
    for (const auto& [from, to] : entities) {
        for (size_t pos = 0; (pos = text.find(from, pos)) != std::string::npos; pos += to.size()) text.replace(pos, from.size(), to);
    }
    return text;
}

std::string_view Section(std::string_view html, std::string_view headline_id)
{
    const auto marker = "id=\"" + std::string(headline_id) + "\"";
    auto start = html.find(marker);
    if (start == std::string_view::npos) return {};
    start = html.find("</h2>", start);
    if (start == std::string_view::npos) return {};
    start += 5;
    const auto end = html.find("<h2", start);
    return html.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start);
}

std::vector<std::string> LinkTitles(std::string_view html)
{
    std::vector<std::string> titles;
    for (size_t pos = 0; (pos = html.find("<a ", pos)) != std::string_view::npos;) {
        const auto tag_end = html.find('>', pos);
        if (tag_end == std::string_view::npos) break;
        const auto tag = html.substr(pos, tag_end - pos);
        pos = tag_end;
        const auto t = tag.find("title=\"");
        if (t == std::string_view::npos) continue;
        const auto value_start = t + 7;
        const auto value_end = tag.find('"', value_start);
        if (value_end == std::string_view::npos) continue;
        auto title = DecodeEntities(std::string(tag.substr(value_start, value_end - value_start)));
        if (title.find(':') != std::string::npos || title.find("(page does not exist)") != std::string::npos) continue;
        AddUnique(titles, Trim(title));
    }
    return titles;
}

std::vector<std::string> ListItems(std::string_view html)
{
    std::vector<std::string> items;
    size_t pos = 0;
    for (;;) {
        size_t end = 0;
        const auto item = Element(html, "li", pos, &end);
        if (end == 0) break;
        AddUnique(items, Clean(item));
        pos = end;
    }
    return items;
}

std::vector<Entry> ListEntries(std::string_view html)
{
    std::vector<Entry> entries;
    const auto add = [&](Entry e) {
        if (!e.name.empty() && std::ranges::none_of(entries, [&](const Entry& x) { return x.name == e.name; })) entries.push_back(std::move(e));
    };
    size_t pos = 0;
    for (;;) {
        size_t end = 0;
        const auto item = Element(html, "li", pos, &end);
        if (end == 0) break;
        pos = end;
        const auto links = LinkTitles(item);
        if (links.empty()) continue;
        Entry e{links.front(), Clean(item)};
        // The link text usually equals the page title; drop it and keep what follows.
        if (const auto at = e.detail.find(e.name); at != std::string::npos) e.detail.erase(0, at + e.name.size());
        else e.detail.clear();
        e.detail = Trim(e.detail);
        add(std::move(e));
    }
    if (entries.empty()) {
        for (auto& title : LinkTitles(html)) add(Entry{std::move(title), {}});
    }
    return entries;
}

Page Parse(std::string_view html)
{
    Page page;

    if (const auto marker = html.find("infobox"); marker != std::string_view::npos) {
        const auto table_start = html.rfind("<table", marker);
        const auto table_end = html.find("</table>", marker);
        if (table_start != std::string_view::npos && table_end != std::string_view::npos) {
            const auto table = html.substr(table_start, table_end - table_start);
            for (size_t pos = 0; (pos = table.find("<tr", pos)) != std::string_view::npos;) {
                const auto row_end = table.find("</tr>", pos);
                const auto row = table.substr(pos, row_end == std::string_view::npos ? std::string_view::npos : row_end - pos);
                pos = row_end == std::string_view::npos ? table.size() : row_end;
                const auto key = Clean(Element(row, "th", 0, nullptr));
                const auto value = Clean(Element(row, "td", 0, nullptr));
                if (!key.empty() && !value.empty()) page.infobox.emplace_back(key, value);
            }
        }
    }

    page.skills_used = ListEntries(Section(html, "Skills"));
    page.skills_offered = ListEntries(Section(html, "Skills_offered"));
    page.items_dropped = ListEntries(Section(html, "Items_dropped"));
    page.notes = ListItems(Section(html, "Notes"));

    const auto armor = Section(html, "Armor_ratings");
    for (size_t pos = 0; (pos = armor.find("<tr", pos)) != std::string_view::npos;) {
        const auto row_end = armor.find("</tr>", pos);
        const auto row = armor.substr(pos, row_end == std::string_view::npos ? std::string_view::npos : row_end - pos);
        pos = row_end == std::string_view::npos ? armor.size() : row_end;
        std::vector<std::string> cells;
        for (size_t c = 0;;) {
            size_t end = 0;
            const auto cell = Element(row, "td", c, &end);
            if (end == 0) break;
            const auto titles = LinkTitles(cell);
            cells.push_back(titles.empty() ? Clean(cell) : titles.front());
            c = end;
        }
        for (size_t i = 0; i + 1 < cells.size(); i += 2) {
            const bool has_digit = std::ranges::any_of(cells[i + 1], [](unsigned char ch) { return std::isdigit(ch); });
            if (!cells[i].empty() && has_digit) page.armor.emplace_back(cells[i], cells[i + 1]);
        }
    }
    return page;
}

}
