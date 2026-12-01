#pragma once

#include <string>

namespace gwr::core::http {

struct Response {
    bool ok = false;
    unsigned status = 0;
    std::string body;
    std::string error;
};

// Blocking HTTPS GET through WinHTTP (follows redirects). Call from a worker thread.
Response Get(const std::wstring& url, unsigned timeout_ms = 8000);

std::string UrlEncode(std::string_view text, char space = '+');

}
