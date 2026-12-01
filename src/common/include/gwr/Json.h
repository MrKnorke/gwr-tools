#pragma once

#include <glaze/glaze.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace gwr::json {

inline constexpr glz::opts kRead{.error_on_unknown_keys = false};
inline constexpr glz::opts kWritePretty{.prettify = true};

bool ReadTextFile(const std::filesystem::path& file, std::string& out);

// Writes to a temp file and swaps it in, so a crash or a concurrent reader
// (launcher vs. in-game core) never sees a half-written file.
bool WriteTextFileAtomic(const std::filesystem::path& file, std::string_view content);

template <class T>
bool FromString(std::string_view text, T& value, std::string* error = nullptr)
{
    std::string buffer(text);
    const auto ec = glz::read<kRead>(value, buffer);
    if (ec) {
        if (error) *error = glz::format_error(ec, buffer);
        return false;
    }
    return true;
}

template <class T>
std::string ToString(const T& value)
{
    std::string buffer;
    (void)glz::write<kWritePretty>(value, buffer);
    return buffer;
}

template <class T>
bool ReadFile(const std::filesystem::path& file, T& value, std::string* error = nullptr)
{
    std::string text;
    if (!ReadTextFile(file, text)) {
        if (error) *error = "file not found";
        return false;
    }
    return FromString(text, value, error);
}

template <class T>
bool WriteFile(const std::filesystem::path& file, const T& value)
{
    return WriteTextFileAtomic(file, ToString(value));
}

}
