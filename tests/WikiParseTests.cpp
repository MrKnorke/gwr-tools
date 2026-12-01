#include <WikiParse.h>

#include <catch2/catch_test_macros.hpp>

namespace {
constexpr std::string_view kPage = R"(
<table class="npc infobox">
<tr><th>Campaign</th><td><a href="/wiki/Prophecies" title="Prophecies">Prophecies</a></td></tr>
<tr><th>Profession</th><td>Elementalist&nbsp;(boss)</td></tr>
<tr><th>Level(s)</th><td>
  24 </td></tr>
</table>
<h2><span class="mw-headline" id="Skills">Skills</span></h2>
<ul><li><a href="/wiki/Fireball" title="Fireball"><img title="File:Fireball.jpg"/></a> <a href="/wiki/Fireball" title="Fireball">Fireball</a></li>
<li><a href="/wiki/Meteor_Shower" title="Meteor Shower">Meteor Shower</a> (<a href="/wiki/Elite" title="Elite">elite</a>)</li></ul>
<h2><span class="mw-headline" id="Armor_ratings">Armor ratings</span></h2>
<table><tr><td><a title="Fire damage">Fire</a></td><td>60 (+40)</td><td><a title="Cold damage">Cold</a></td><td>60</td></tr></table>
<h2><span class="mw-headline" id="Items_dropped">Items dropped</span></h2>
<ul><li><a href="/wiki/Gold" title="Gold &amp; coins">Gold</a></li><li><a title="Category:Drops">x</a></li>
<li><a href="/wiki/Fenrir%27s_Bastion" title="Fenrir's Bastion">Fenrir&#39;s Bastion</a> (<a href="/wiki/Unique" title="Unique">unique</a>)</li></ul>
<h2><span class="mw-headline" id="Notes">Notes</span></h2>
<ul><li>Casts <b>Meteor Shower</b> often.</li><li>  Resurrects   allies. </li></ul>
<h2><span class="mw-headline" id="Trivia">Trivia</span></h2>
)";
}

TEST_CASE("wiki page: infobox rows become key/value pairs")
{
    const auto page = gwr::wiki::Parse(kPage);
    REQUIRE(page.infobox.size() == 3);
    CHECK(page.infobox[0] == std::pair<std::string, std::string>{"Campaign", "Prophecies"});
    CHECK(page.infobox[1].second == "Elementalist (boss)");
    CHECK(page.infobox[2] == std::pair<std::string, std::string>{"Level(s)", "24"});
}

TEST_CASE("wiki page: sections, links, list items and armor")
{
    const auto page = gwr::wiki::Parse(kPage);
    using gwr::wiki::Entry;
    CHECK(page.skills_used == std::vector<Entry>{{"Fireball", ""}, {"Meteor Shower", "(elite)"}});
    CHECK(page.items_dropped == std::vector<Entry>{{"Gold & coins", ""}, {"Fenrir's Bastion", "(unique)"}});
    CHECK(page.notes == std::vector<std::string>{"Casts Meteor Shower often.", "Resurrects allies."});
    REQUIRE(page.armor.size() == 2);
    CHECK(page.armor[0] == std::pair<std::string, std::string>{"Fire damage", "60 (+40)"});
    CHECK(page.skills_offered.empty());
    CHECK_FALSE(page.Empty());
}

TEST_CASE("wiki page: sections without a list fall back to plain links")
{
    const auto entries = gwr::wiki::ListEntries(R"(<p><a title="Gash">Gash</a> and <a title="Sever Artery">Sever Artery</a></p>)");
    CHECK(entries == std::vector<gwr::wiki::Entry>{{"Gash", ""}, {"Sever Artery", ""}});
}

TEST_CASE("wiki page: missing sections are empty")
{
    CHECK(gwr::wiki::Parse("<html>nothing here</html>").Empty());
    CHECK(gwr::wiki::Section("<h2><span id=\"Notes\">N</span></h2>text", "Notes") == "text");
}
