#pragma once

// Texture hashes and files as texture mods (gMod / uMod / TexMod) use them. No Direct3D here,
// so the unit tests can cover it.

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace gwr::texmod {

// Hash gMod looks a texture up by ("GW.EXE_0x<hash>.dds"): CRC-32 (IEEE, reflected) over the
// top mip level without the final XOR, the pixel rows packed without pitch padding.
uint32_t Hash(std::span<const uint8_t> level0);

// "GW.EXE_0x1234ABCD.dds"
std::string FileName(uint32_t hash);

// Pixel layouts the recorder can save, named after their D3DFORMAT.
enum class Format : uint32_t {
    Unknown = 0,
    A8R8G8B8,
    X8R8G8B8,
    R5G6B5,
    X1R5G5B5,
    A1R5G5B5,
    A4R4G4B4,
    A8,
    L8,
    A8L8,
    DXT1,
    DXT3,
    DXT5,
};

const char* FormatName(Format f);
bool IsBlockCompressed(Format f);
// Bytes per pixel (uncompressed) or per 4x4 block (DXT); 0 for Unknown.
uint32_t UnitBytes(Format f);
// Size of a packed top mip level, 0 for Unknown.
size_t LevelSize(Format f, uint32_t width, uint32_t height);

// A complete .dds file (header + one mip level of packed data). Empty when the format is unknown
// or the data does not have LevelSize bytes.
std::string MakeDds(Format f, uint32_t width, uint32_t height, std::span<const uint8_t> level0);

}
