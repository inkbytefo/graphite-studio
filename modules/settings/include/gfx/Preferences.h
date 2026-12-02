#pragma once
#include "gfx/Backend.h"
#include <filesystem>
#include <string>

namespace gfx {
Backend ReadPreference(const std::filesystem::path& file);
bool StorePreference(const std::filesystem::path& file, Backend value, std::string& error);
}
