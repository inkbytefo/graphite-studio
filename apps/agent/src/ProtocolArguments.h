#pragma once
#include <nlohmann/json.hpp>
#include "core/Layer.h"
#include <initializer_list>
#include <string>
#include <string_view>

namespace agent::protocol {

using Json = nlohmann::json;

void Require(bool value, const std::string& message, const char* code = "invalid_argument");
const Json& Field(const Json& args, const char* key);
int Int(const Json& value, int min, int max);
std::uint64_t Identifier(const Json& value, bool allowRoot = false);
std::uint64_t Id(const Json& args, const char* key);
float Number(const Json& value, float min, float max);
std::string String(const Json& value, std::size_t limit);
void Fields(const Json& obj, std::initializer_list<std::string_view> allowed);
const char* KindId(core::LayerKind kind);

} // namespace agent::protocol
