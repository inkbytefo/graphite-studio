#pragma once
#include <optional>
#include <span>
#include <string_view>

namespace gfx {
enum class Backend { Auto, Vulkan, OpenGL, Direct3D12, Metal };
std::span<const Backend> AvailableBackends();
std::string_view BackendKey(Backend backend);
std::string_view BackendLabel(Backend backend);
std::optional<Backend> ParseBackend(std::string_view key);
} // namespace gfx
