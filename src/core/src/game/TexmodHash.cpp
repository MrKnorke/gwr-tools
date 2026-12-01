#include "TexmodHash.h"

#include <array>
#include <cstring>
#include <format>

namespace gwr::texmod {

namespace {

const std::array<uint32_t, 256>& CrcTable()
{
    static const auto table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    return table;
}

constexpr uint32_t FourCC(char a, char b, char c, char d)
{
    return static_cast<uint32_t>(static_cast<uint8_t>(a)) | (static_cast<uint32_t>(static_cast<uint8_t>(b)) << 8) |
           (static_cast<uint32_t>(static_cast<uint8_t>(c)) << 16) | (static_cast<uint32_t>(static_cast<uint8_t>(d)) << 24);
}

// DDS_PIXELFORMAT flags
constexpr uint32_t kAlphaPixels = 0x1, kAlpha = 0x2, kFourCC = 0x4, kRgb = 0x40, kLuminance = 0x20000;

struct PixelFormat {
    uint32_t flags = 0, fourcc = 0, bits = 0, r = 0, g = 0, b = 0, a = 0;
};

PixelFormat PixelFormatOf(Format f)
{
    switch (f) {
    case Format::A8R8G8B8: return {kRgb | kAlphaPixels, 0, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000};
    case Format::X8R8G8B8: return {kRgb, 0, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0};
    case Format::R5G6B5: return {kRgb, 0, 16, 0xF800, 0x07E0, 0x001F, 0};
    case Format::X1R5G5B5: return {kRgb, 0, 16, 0x7C00, 0x03E0, 0x001F, 0};
    case Format::A1R5G5B5: return {kRgb | kAlphaPixels, 0, 16, 0x7C00, 0x03E0, 0x001F, 0x8000};
    case Format::A4R4G4B4: return {kRgb | kAlphaPixels, 0, 16, 0x0F00, 0x00F0, 0x000F, 0xF000};
    case Format::A8: return {kAlpha, 0, 8, 0, 0, 0, 0xFF};
    case Format::L8: return {kLuminance, 0, 8, 0xFF, 0, 0, 0};
    case Format::A8L8: return {kLuminance | kAlphaPixels, 0, 16, 0x00FF, 0, 0, 0xFF00};
    case Format::DXT1: return {kFourCC, FourCC('D', 'X', 'T', '1')};
    case Format::DXT3: return {kFourCC, FourCC('D', 'X', 'T', '3')};
    case Format::DXT5: return {kFourCC, FourCC('D', 'X', 'T', '5')};
    default: return {};
    }
}

}

uint32_t Hash(std::span<const uint8_t> level0)
{
    const auto& table = CrcTable();
    uint32_t crc = 0xFFFFFFFFu;
    for (const uint8_t byte : level0) crc = table[(crc ^ byte) & 0xFF] ^ (crc >> 8);
    return crc;  // no final XOR: that is what texture mods use
}

std::string FileName(uint32_t hash)
{
    return std::format("GW.EXE_0x{:08X}.dds", hash);
}

const char* FormatName(Format f)
{
    switch (f) {
    case Format::A8R8G8B8: return "A8R8G8B8";
    case Format::X8R8G8B8: return "X8R8G8B8";
    case Format::R5G6B5: return "R5G6B5";
    case Format::X1R5G5B5: return "X1R5G5B5";
    case Format::A1R5G5B5: return "A1R5G5B5";
    case Format::A4R4G4B4: return "A4R4G4B4";
    case Format::A8: return "A8";
    case Format::L8: return "L8";
    case Format::A8L8: return "A8L8";
    case Format::DXT1: return "DXT1";
    case Format::DXT3: return "DXT3";
    case Format::DXT5: return "DXT5";
    default: return "unknown";
    }
}

bool IsBlockCompressed(Format f)
{
    return f == Format::DXT1 || f == Format::DXT3 || f == Format::DXT5;
}

uint32_t UnitBytes(Format f)
{
    switch (f) {
    case Format::A8R8G8B8:
    case Format::X8R8G8B8: return 4;
    case Format::R5G6B5:
    case Format::X1R5G5B5:
    case Format::A1R5G5B5:
    case Format::A4R4G4B4:
    case Format::A8L8: return 2;
    case Format::A8:
    case Format::L8: return 1;
    case Format::DXT1: return 8;
    case Format::DXT3:
    case Format::DXT5: return 16;
    default: return 0;
    }
}

size_t LevelSize(Format f, uint32_t width, uint32_t height)
{
    const size_t unit = UnitBytes(f);
    if (IsBlockCompressed(f)) return ((static_cast<size_t>(width) + 3) / 4) * ((static_cast<size_t>(height) + 3) / 4) * unit;
    return static_cast<size_t>(width) * height * unit;
}

std::string MakeDds(Format f, uint32_t width, uint32_t height, std::span<const uint8_t> level0)
{
    const auto pf = PixelFormatOf(f);
    if (!pf.flags || width == 0 || height == 0 || level0.size() != LevelSize(f, width, height)) return {};

    std::array<uint32_t, 32> header{};  // DDS_HEADER is 124 bytes = 31 dwords, plus the magic
    header[0] = FourCC('D', 'D', 'S', ' ');
    header[1] = 124;
    header[2] = 0x1 | 0x2 | 0x4 | 0x1000 | (IsBlockCompressed(f) ? 0x80000u : 0x8u);  // caps|height|width|pixelformat|linearsize/pitch
    header[3] = height;
    header[4] = width;
    header[5] = IsBlockCompressed(f) ? static_cast<uint32_t>(level0.size()) : width * UnitBytes(f);
    header[7] = 1;  // mip map count
    header[19] = 32;  // DDS_PIXELFORMAT size
    header[20] = pf.flags;
    header[21] = pf.fourcc;
    header[22] = pf.bits;
    header[23] = pf.r;
    header[24] = pf.g;
    header[25] = pf.b;
    header[26] = pf.a;
    header[27] = 0x1000;  // DDSCAPS_TEXTURE

    std::string file(sizeof(header) + level0.size(), '\0');
    std::memcpy(file.data(), header.data(), sizeof(header));
    std::memcpy(file.data() + sizeof(header), level0.data(), level0.size());
    return file;
}

}
