#include <gwr/KeyNames.h>

#include <catch2/catch_test_macros.hpp>

using gwr::keys::Parse;

TEST_CASE("single keys use German names and English aliases")
{
    CHECK(Parse("einfg").label == "Einfg");
    CHECK(Parse("Insert").label == "Ins");
    CHECK(Parse("entf").keys == Parse("del").keys);
    CHECK(Parse("Pos1").keys.front().vk == 0x24);
    CHECK(Parse("bild auf").label == "Bild↑");
    CHECK(Parse("F12").keys.front().scan == 0x58);
    CHECK(Parse("esc").valid());
}

TEST_CASE("modifiers come first, whatever the typed order")
{
    const auto r = Parse("3+strg");
    REQUIRE(r.valid());
    REQUIRE(r.keys.size() == 2);
    CHECK(r.keys[0].modifier);
    CHECK(r.keys[1].vk == '3');
    CHECK(r.label == "3+Strg");
}

TEST_CASE("German QWERTZ positions: Y and Z are swapped compared to QWERTY")
{
    CHECK(Parse("z").keys.front().scan == 0x15);
    CHECK(Parse("y").keys.front().scan == 0x2C);
}

TEST_CASE("characters on the Shift and AltGr layers become combinations")
{
    const auto star = Parse("*");
    REQUIRE(star.valid());
    REQUIRE(star.keys.size() == 2);
    CHECK(star.keys[0].scan == 0x2A);
    CHECK(star.keys[1].scan == 0x1B);

    const auto at = Parse("@");
    REQUIRE(at.keys.size() == 2);
    CHECK(at.keys[0].extended);
    CHECK(at.keys[1].scan == 0x10);
}

TEST_CASE("umlauts and their spelled-out names map to the same key")
{
    CHECK(Parse("ü").keys == Parse("ue").keys);
    CHECK(Parse("Ö").keys == Parse("oe").keys);
    CHECK(Parse("ß").label == "ß");
}

TEST_CASE("numpad keys in GWR notation")
{
    CHECK(Parse("1 (ZB)").label == "1 (ZB)");
    CHECK(Parse("1 (ZB)").keys == Parse("num1").keys);
    CHECK(Parse("+ (ZB)").valid());
    CHECK(Parse("strg+num+").valid());
    CHECK(Parse("strg++").keys.back().scan == 0x1B);
}

TEST_CASE("invalid input explains what is wrong")
{
    CHECK_FALSE(Parse("").valid());
    CHECK(Parse("foo").error.find("Unknown key") != std::string::npos);
    CHECK(Parse("strg+").error.find("Missing key") != std::string::npos);
    CHECK(Parse("a+a").error.find("twice") != std::string::npos);
    CHECK_FALSE(Parse("a+b+c+d+e").valid());
}

TEST_CASE("German Windows key names from GetKeyNameText are understood")
{
    CHECK(Parse("NACH-LINKS").keys == Parse("links").keys);
    CHECK(Parse("1 (ZEHNERTASTATUR)").keys == Parse("num1").keys);
    CHECK(Parse("STRG+BILD-AUF").valid());
    CHECK(Parse("UMSCHALT+F3").valid());
}

#include <gwr/KeyCombo.h>

TEST_CASE("key combos reduce to one main key plus modifiers")
{
    const auto c = gwr::keys::ParseCombo("Strg+F12");
    CHECK(c.vk == 0x7B);
    CHECK(c.ctrl);
    CHECK_FALSE(c.shift);
    CHECK(gwr::keys::ParseCombo("Shift+Mouse4").vk == gwr::keys::kVkMouse4);
    CHECK(gwr::keys::ParseCombo("Shift+Mouse4").shift);
    CHECK_FALSE(gwr::keys::ParseCombo("a+b").valid());
    CHECK_FALSE(gwr::keys::ParseCombo("Strg").valid());
    CHECK(gwr::keys::ParseCombo("1 (ZB)").vk == 0x61);
}
