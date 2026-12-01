#pragma once

#include <string>
#include <string_view>

namespace gwr::text {

std::wstring Widen(std::string_view utf8);
std::string Narrow(std::wstring_view wide);

std::string ToLowerAscii(std::string_view s);
std::string_view Trim(std::string_view s);

// Case-insensitive (ASCII) substring match, used by the tile search.
bool ContainsIgnoreCase(std::string_view haystack, std::string_view needle);

}
