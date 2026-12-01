// Ported from GWR-Hub Tests/healbot/HealbotGridLayoutTests.java.
#include <HealbotLayout.h>

#include <catch2/catch_test_macros.hpp>

using namespace gwr::healbot::layout;

TEST_CASE("rowAt splits the height evenly")
{
    CHECK(RowAt(0, 400, 4) == 0);
    CHECK(RowAt(99.9f, 400, 4) == 0);
    CHECK(RowAt(100, 400, 4) == 1);
    CHECK(RowAt(399.9f, 400, 4) == 3);
}

TEST_CASE("rowAt/colAt return -1 outside the grid")
{
    CHECK(RowAt(-1, 400, 4) == -1);
    CHECK(RowAt(400, 400, 4) == -1);
    CHECK(ColAt(5, 0, 4) == -1);
    CHECK(ColAt(5, 100, 0) == -1);
}

TEST_CASE("colAt works with sizes that don't divide evenly")
{
    CHECK(ColAt(32, 100, 3) == 0);
    CHECK(ColAt(34, 100, 3) == 1);
    CHECK(ColAt(99, 100, 3) == 2);
}

TEST_CASE("rowCenterY is the vertical middle of the row and clamps the row")
{
    CHECK(RowCenterY(0, 400, 4) == 50.0f);
    CHECK(RowCenterY(3, 400, 4) == 350.0f);
    CHECK(RowCenterY(0, 40, 1) == 20.0f);
    CHECK(RowCenterY(9, 400, 4) == 350.0f);
    CHECK(RowCenterY(-2, 400, 4) == 50.0f);
}

TEST_CASE("minSize takes the larger of per-cell minimum and total minimum")
{
    CHECK(MinSize(2, 16, 72) == 72);
    CHECK(MinSize(8, 16, 72) == 128);
    CHECK(MinSize(0, 16, 72) == 72);
}

TEST_CASE("fitRect keeps, moves back and limits rectangles")
{
    CHECK(FitRect(10, 20, 300, 200, 50, 50, 1000, 500) == Rect{10, 20, 300, 200});
    CHECK(FitRect(900, 450, 300, 200, 50, 50, 1000, 500) == Rect{700, 300, 300, 200});
    CHECK(FitRect(-40, -10, 300, 200, 50, 50, 1000, 500) == Rect{0, 0, 300, 200});
    CHECK(FitRect(0, 0, 10, 10, 50, 60, 1000, 500) == Rect{0, 0, 50, 60});
    CHECK(FitRect(30, 30, 2000, 900, 50, 60, 1000, 500) == Rect{0, 0, 1000, 500});
}

TEST_CASE("resizeRect keeps the top-left corner and stops at the screen edge")
{
    CHECK(ResizeRect(600, 100, 900, 250, 50, 50, 1000, 500) == Rect{600, 100, 400, 250});
    CHECK(ResizeRect(600, 100, 300, 800, 50, 50, 1000, 500) == Rect{600, 100, 300, 400});
    CHECK(ResizeRect(100, 100, -500, 5, 80, 60, 1000, 500) == Rect{100, 100, 80, 60});
    CHECK(ResizeRect(990, 100, 10, 60, 80, 60, 1000, 500) == Rect{920, 100, 80, 60});
}

TEST_CASE("toggleAnchor: above, below, corner, on screen")
{
    using A = std::array<int, 2>;
    CHECK(ToggleAnchor(100, 200, 300, 150, 36, 1000, 500) == A{100, 164});
    CHECK(ToggleAnchor(100, 10, 300, 150, 36, 1000, 500) == A{100, 160});
    CHECK(ToggleAnchor(0, 0, 300, 480, 36, 1000, 500) == A{0, 0});
    CHECK(ToggleAnchor(990, 200, 10, 50, 36, 1000, 500) == A{964, 164});
    CHECK(ToggleAnchor(-20, 200, 300, 50, 36, 1000, 500) == A{0, 164});
}

TEST_CASE("defaults are inside their ranges")
{
    CHECK((kDefaultRows >= kMinRows && kDefaultRows <= kMaxRows));
    CHECK((kDefaultCols >= kMinCols && kDefaultCols <= kMaxCols));
    CHECK(kMinDelayMs == 20);
    CHECK(kMaxDelayMs == 300);
    CHECK(kDefaultDelayMs == 100);
    CHECK(DefaultKey(0) == "1");
    CHECK(DefaultKey(7) == "8");
    CHECK(DefaultSelectKey(0).empty());
    CHECK(DefaultSlot(0) == 1);
    CHECK(DefaultSlot(7) == 8);
}

TEST_CASE("column colors and tints")
{
    CHECK(ColumnColorCount() == 6);
    CHECK(std::string(kColorNames[0]) == "None");
    CHECK(std::string(kColorNames[5]) == "White");
    CHECK(ColumnTintArgb(kColorNone) == 0u);
    for (int i = 1; i < ColumnColorCount(); ++i) {
        const auto tint = ColumnTintArgb(i);
        const auto alpha = tint >> 24;
        CHECK((alpha > 0 && alpha <= 0x40));
        CHECK((ColumnSwatchArgb(i) & 0xFFFFFF) == (tint & 0xFFFFFF));
        CHECK((ColumnSwatchArgb(i) >> 24) == 0xFFu);
    }
    CHECK(NormalizeColor(-1) == 0);
    CHECK(NormalizeColor(99) == 0);
    CHECK(NormalizeColor(3) == 3);
    CHECK(ColumnTintArgb(42) == 0u);
}
