#pragma once

#include "core/BrushEngine.h"

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace core {

struct BrushDefinition {
    std::string id;
    std::string name;
    std::string family;
    BrushParams params;
    bool smudgeVisible = false;
};

std::span<const BrushDefinition> BuiltinBrushes();
const BrushDefinition* FindBuiltinBrush(std::string_view id);

// Portable .gbrush v1. Embeds exact tip/grain coverage, never the runtime
// smudge source. Save publishes atomically and does not overwrite by default.
bool SaveBrush(const std::filesystem::path& path, const BrushDefinition& brush, std::string& error,
               bool replace = false);
std::optional<BrushDefinition> LoadBrush(const std::filesystem::path& path, std::string& error);

} // namespace core
