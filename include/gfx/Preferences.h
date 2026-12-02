#pragma once
#include "gfx/Device.h"
#include <filesystem>
#include <optional>
#include <span>
#include <string>

namespace gfx {
std::span<const Backend> AvailableBackends();
std::string_view BackendKey(Backend backend);
std::string_view BackendLabel(Backend backend);
std::optional<Backend> ParseBackend(std::string_view key);
Backend ReadPreference(const std::filesystem::path& file);
bool StorePreference(const std::filesystem::path& file, Backend value, std::string& error);
}
