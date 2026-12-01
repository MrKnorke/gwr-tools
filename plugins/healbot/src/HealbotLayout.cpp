#include "HealbotLayout.h"

#include <algorithm>

namespace gwr::healbot::layout {

namespace {
constexpr std::array<uint32_t, 6> kSwatches = {0x00000000, 0xFFE5484D, 0xFFF5D90A, 0xFF3B82F6, 0xFF30C463, 0xFFFFFFFF};
constexpr std::array<uint32_t, 6> kTintAlpha = {0x00, 0x33, 0x2B, 0x33, 0x2E, 0x24};

int IndexAt(float pos, int size, int count)
{
    if (size <= 0 || count <= 0 || pos < 0 || pos >= static_cast<float>(size)) return -1;
    return std::min(count - 1, static_cast<int>(pos * static_cast<float>(count) / static_cast<float>(size)));
}
}

int ColumnColorCount()
{
    return static_cast<int>(kSwatches.size());
}

int NormalizeColor(int index)
{
    return index >= 0 && index < ColumnColorCount() ? index : kColorNone;
}

uint32_t ColumnSwatchArgb(int index)
{
    return kSwatches[static_cast<size_t>(NormalizeColor(index))];
}

uint32_t ColumnTintArgb(int index)
{
    const auto i = static_cast<size_t>(NormalizeColor(index));
    return (kTintAlpha[i] << 24) | (kSwatches[i] & 0x00FFFFFF);
}

std::string DefaultKey(int col)
{
    return std::to_string(col + 1);
}

std::string DefaultSelectKey(int)
{
    return {};
}

int DefaultSlot(int col)
{
    return Clamp(col + 1, 1, 8);
}

int Clamp(int v, int min, int max)
{
    return std::max(min, std::min(v, max));
}

int RowAt(float y, int height, int rows)
{
    return IndexAt(y, height, rows);
}

int ColAt(float x, int width, int cols)
{
    return IndexAt(x, width, cols);
}

float RowCenterY(int row, int height, int rows)
{
    if (rows <= 0) return static_cast<float>(height) / 2.0f;
    return (static_cast<float>(Clamp(row, 0, rows - 1)) + 0.5f) * static_cast<float>(height) / static_cast<float>(rows);
}

float LineAt(int index, int size, int count)
{
    return count <= 0 ? 0.0f : static_cast<float>(index) * static_cast<float>(size) / static_cast<float>(count);
}

int MinSize(int count, int min_cell, int min_total)
{
    return std::max(std::max(1, count) * min_cell, min_total);
}

Rect FitRect(int x, int y, int w, int h, int min_w, int min_h, int screen_w, int screen_h)
{
    const int nw = Clamp(w, std::min(min_w, screen_w), screen_w);
    const int nh = Clamp(h, std::min(min_h, screen_h), screen_h);
    const int nx = Clamp(x, 0, std::max(0, screen_w - nw));
    const int ny = Clamp(y, 0, std::max(0, screen_h - nh));
    return {nx, ny, nw, nh};
}

Rect ResizeRect(int x, int y, int w, int h, int min_w, int min_h, int screen_w, int screen_h)
{
    const int nw = std::max(min_w, std::min(w, screen_w - x));
    const int nh = std::max(min_h, std::min(h, screen_h - y));
    return FitRect(x, y, nw, nh, min_w, min_h, screen_w, screen_h);
}

std::array<int, 2> ToggleAnchor(int gx, int gy, int gw, int gh, int size, int screen_w, int screen_h)
{
    (void)gw;
    const int x = Clamp(gx, 0, std::max(0, screen_w - size));
    int y;
    if (gy - size >= 0) y = gy - size;
    else if (gy + gh + size <= screen_h) y = gy + gh;
    else y = std::max(0, gy);
    return {x, y};
}

}
