#pragma once

#include <array>
#include <cstdint>
#include <string>

// Pure geometry and value ranges of the healbot grid, ported 1:1 from the GWR Hub app
// (HealbotGridLayout.java). Coordinates are pixels; "local" means relative to the
// grid's top-left corner. Unit tested, no game or ImGui dependencies.
namespace gwr::healbot::layout {

inline constexpr int kMinRows = 1;
inline constexpr int kMaxRows = 8;
inline constexpr int kDefaultRows = 4;

inline constexpr int kMinCols = 1;
inline constexpr int kMaxCols = 8;
inline constexpr int kDefaultCols = 4;

// Pause between selecting the party member and using the skill, so the game takes the new target.
inline constexpr int kMinDelayMs = 20;
inline constexpr int kMaxDelayMs = 300;
inline constexpr int kDefaultDelayMs = 100;
inline constexpr int kDelayStepMs = 10;

// Column colors: 0 = none, then red, yellow, blue, green, white (the saved value is the index).
inline constexpr int kColorNone = 0;
inline constexpr std::array<const char*, 6> kColorNames = {"None", "Red", "Yellow", "Blue", "Green", "White"};

using Rect = std::array<int, 4>;  // x, y, w, h

int ColumnColorCount();
int NormalizeColor(int index);
uint32_t ColumnSwatchArgb(int index);  // opaque color for the picker, 0 for "none"
uint32_t ColumnTintArgb(int index);    // very transparent fill so HP bars stay visible

std::string DefaultKey(int col);        // skill keys "1", "2", ...
std::string DefaultSelectKey(int row);  // empty: the game has no fixed "select party member" keys
int DefaultSlot(int col);               // skill bar slot 1..8

int Clamp(int v, int min, int max);

int RowAt(float y, int height, int rows);  // -1 outside
int ColAt(float x, int width, int cols);
float RowCenterY(int row, int height, int rows);
float LineAt(int index, int size, int count);
int MinSize(int count, int min_cell, int min_total);

// Fit {x, y, w, h} into the screen: size between minimum and screen, then position so all of it is visible.
Rect FitRect(int x, int y, int w, int h, int min_w, int min_h, int screen_w, int screen_h);

// Resize at the right/bottom edge: the top-left corner stays, growth stops at the screen edge.
Rect ResizeRect(int x, int y, int w, int h, int min_w, int min_h, int screen_w, int screen_h);

// Top-left of the eye toggle (square, edge `size`) for grid {gx, gy, gw, gh}: left-aligned
// above, else below, else inside the top-left corner.
std::array<int, 2> ToggleAnchor(int gx, int gy, int gw, int gh, int size, int screen_w, int screen_h);

}
