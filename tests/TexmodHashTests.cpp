// Texture mod hashes and .dds files written by the texture recorder.
#include <TexmodHash.h>

#include <catch2/catch_test_macros.hpp>

#include <cstring>
#include <string_view>
#include <vector>

using namespace gwr::texmod;

namespace {

std::span<const uint8_t> Bytes(std::string_view s)
{
    return {reinterpret_cast<const uint8_t*>(s.data()), s.size()};
}

uint32_t Dword(const std::string& file, size_t index)
{
    uint32_t v = 0;
    std::memcpy(&v, file.data() + index * 4, 4);
    return v;
}

}

TEST_CASE("texmod hash is CRC-32 without the final XOR")
{
    // Standard CRC-32 of "123456789" is 0xCBF43926; texture mods skip the final inversion.
    CHECK(Hash(Bytes("123456789")) == ~0xCBF43926u);
    CHECK(Hash({}) == 0xFFFFFFFFu);
    CHECK(FileName(0x25DC3519) == "GW.EXE_0x25DC3519.dds");
}

TEST_CASE("level sizes for packed and block compressed formats")
{
    CHECK(LevelSize(Format::A8R8G8B8, 128, 64) == 128 * 64 * 4);
    CHECK(LevelSize(Format::A4R4G4B4, 16, 16) == 16 * 16 * 2);
    CHECK(LevelSize(Format::DXT1, 64, 64) == 16 * 16 * 8);
    CHECK(LevelSize(Format::DXT5, 2, 2) == 16);  // partial blocks round up
    CHECK(LevelSize(Format::Unknown, 64, 64) == 0);
}

TEST_CASE("dds files carry a valid header and the pixel data")
{
    const std::vector<uint8_t> pixels(LevelSize(Format::DXT1, 8, 4), 0xAB);
    const auto dds = MakeDds(Format::DXT1, 8, 4, pixels);
    REQUIRE(dds.size() == 128 + pixels.size());
    CHECK(dds.substr(0, 4) == "DDS ");
    CHECK(Dword(dds, 1) == 124);
    CHECK(Dword(dds, 3) == 4);  // height
    CHECK(Dword(dds, 4) == 8);  // width
    CHECK(dds.substr(84, 4) == "DXT1");
    CHECK(static_cast<uint8_t>(dds.back()) == 0xAB);

    const std::vector<uint8_t> argb(LevelSize(Format::A8R8G8B8, 2, 2), 0);
    const auto rgba = MakeDds(Format::A8R8G8B8, 2, 2, argb);
    REQUIRE(rgba.size() == 128 + 16);
    CHECK(Dword(rgba, 22) == 32);          // bit count
    CHECK(Dword(rgba, 26) == 0xFF000000);  // alpha mask

    CHECK(MakeDds(Format::A8R8G8B8, 4, 4, pixels).empty());  // wrong size
    CHECK(MakeDds(Format::Unknown, 2, 2, {}).empty());
}
