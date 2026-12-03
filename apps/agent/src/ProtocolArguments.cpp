#include "ProtocolArguments.h"
#include "EditorContract.h"
#include <algorithm>
#include <cmath>

namespace agent::protocol {
void Require(bool value, const std::string& message, const char* code) {
    if (!value) throw ProtocolError(code, message);
}

const Json& Field(const Json& args, const char* key) {
    if (!args.is_object() || !args.contains(key)) throw ProtocolError("invalid_argument", std::string("Missing field: ") + key);
    return args.at(key);
}

int Int(const Json& value, int min, int max) {
    Require(value.is_number_integer(), "Expected an integer.");
    if (value.is_number_unsigned()) {
        Require(value.get<std::uint64_t>() <= static_cast<std::uint64_t>(max), "Integer out of range.");
    }
    const auto number = value.get<std::int64_t>();
    Require(number >= min && number <= max, "Integer out of range.");
    return static_cast<int>(number);
}

std::uint64_t Identifier(const Json& value, bool allowRoot) {
    Require(value.is_number_unsigned() || (value.is_number_integer() && value.get<std::int64_t>() >= 0),
        "Expected an integer identifier.");
    const auto id = value.get<std::uint64_t>();
    Require(allowRoot || id > 0, "Expected a positive identifier.");
    return id;
}

std::uint64_t Id(const Json& args, const char* key) {
    return Identifier(Field(args, key));
}

float Number(const Json& value, float min, float max) {
    Require(value.is_number(), "Expected a number.");
    const double number = value.get<double>();
    Require(std::isfinite(number) && number >= min && number <= max, "Number out of range.");
    return static_cast<float>(number);
}

std::string String(const Json& value, std::size_t limit) {
    Require(value.is_string(), "Expected a string.");
    auto text = value.get<std::string>();
    Require(!text.empty() && text.size() <= limit && text.find('\0') == std::string::npos,
        "Invalid string length or NUL character.");
    return text;
}

void Fields(const Json& obj, std::initializer_list<std::string_view> allowed) {
    Require(obj.is_object(), "Expected an object.");
    for (const auto& item : obj.items())
        Require(std::find(allowed.begin(), allowed.end(), item.key()) != allowed.end(), "Unknown field: " + item.key());
}

const char* KindId(core::LayerKind kind) {
    using core::LayerKind;
    switch (kind) {
    case LayerKind::Raster: return "raster";
    case LayerKind::BrightnessContrast: return "brightness_contrast";
    case LayerKind::Levels: return "levels";
    case LayerKind::Curves: return "curves";
    case LayerKind::BlackWhite: return "black_white";
    case LayerKind::Group: return "group";
    case LayerKind::HueSaturation: return "hue_saturation";
    case LayerKind::Vector: return "vector";
    }
    throw std::runtime_error("Unknown layer kind.");
}

} // namespace agent::protocol
