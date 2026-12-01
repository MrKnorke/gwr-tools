#pragma once

#include <gwr/sdk/Module.h>

#include <string>

namespace gwr::core::toasts {

void Push(sdk::LogLevel level, std::string text);
void Draw(float top_offset);

}
