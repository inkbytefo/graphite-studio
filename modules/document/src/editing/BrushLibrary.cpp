#include "core/BrushLibrary.h"
#include "core/BrushTipTexture.h"
#include "core/StagedFile.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace core {
namespace {
using Data = std::vector<unsigned char>;

constexpr std::string_view Magic = "GBRUSH\r\n";
constexpr std::uint32_t FormatVersion = 1;
constexpr std::uint32_t MaxId = 64, MaxText = 128;
constexpr std::size_t MaxArchive = 2 * std::size_t(BrushTipTexture::MaxSide) * BrushTipTexture::MaxSide + 4096;
constexpr auto KnownFlags = 0x7fu;

bool ValidId(std::string_view id) {
    if (id.empty() || id.size() > MaxId || id.front() == '-' || id.back() == '-') return false;
    bool separator = false;
    for (char c : id) {
        if (c == '-' && !separator) separator = true;
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) separator = false;
        else return false;
    }
    return true;
}

bool ValidText(std::string_view text) {
    if (text.empty() || text.size() > MaxText) return false;
    for (std::size_t offset = 0; offset < text.size();) {
        const auto first = static_cast<unsigned char>(text[offset++]);
        if (first < 0x80) {
            if (first < 0x20 || first == 0x7f) return false;
            continue;
        }
        const auto count = first >= 0xf0 ? 3u : first >= 0xe0 ? 2u : 1u;
        if (first < 0xc2 || first > 0xf4 || count > text.size() - offset) return false;
        const auto second = static_cast<unsigned char>(text[offset]);
        if ((first == 0xe0 && second < 0xa0) || (first == 0xed && second >= 0xa0) ||
            (first == 0xf0 && second < 0x90) || (first == 0xf4 && second > 0x8f)) return false;
        for (unsigned i = 0; i < count; ++i) {
            const auto c = static_cast<unsigned char>(text[offset++]);
            if ((c & 0xc0u) != 0x80u) return false;
        }
    }
    return true;
}

bool Range(float value, float low, float high) {
    return std::isfinite(value) && value >= low && value <= high;
}

bool Unit(float value) { return Range(value, 0, 1); }

bool Valid(const BrushDefinition& brush) {
    const auto& p = brush.params;
    const auto& d = p.dynamics;
    const auto unit = [](const auto& values) { return std::ranges::all_of(values, Unit); };
    return ValidId(brush.id) && ValidText(brush.name) && ValidText(brush.family) &&
        Range(p.size, 1, 500) && Unit(p.hardness) && Unit(p.opacity) && Unit(p.flow) &&
        Range(p.spacing, BrushMinSpacing, BrushMaxSpacing) && Unit(p.smoothing) && Unit(p.smudgeStrength) &&
        unit(p.color) && (p.tip == BrushTip::Round || p.tip == BrushTip::Square || p.tip == BrushTip::Diamond) &&
        Range(d.taperStart, 0, 2048) && Range(d.taperEnd, 0, 2048) && Unit(d.taperFloor) &&
        Range(d.angle, -180, 180) && Range(d.jitterAngle, 0, 180) && Unit(d.jitterSize) && Unit(d.jitterOpacity) &&
        Range(d.grainScale, 1, 4096) && Unit(d.grainDepth) &&
        unit(d.sizeCurve) && unit(d.opacityCurve) && unit(d.flowCurve) &&
        (d.deposit == BrushDeposit::BuildUp || d.deposit == BrushDeposit::EvenOpacity) &&
        (!brush.smudgeVisible || p.smudge);
}

bool HasBrushExtension(const std::filesystem::path& path) {
    auto extension = path.extension().u8string();
    for (auto& c : extension)
        if (c >= u8'A' && c <= u8'Z') c += u8'a' - u8'A';
    return extension == u8".gbrush";
}

void Require(bool condition, const char* error) {
    if (!condition) throw std::runtime_error(error);
}

template<class Params, class Fn>
void VisitFloats(Params& p, Fn visit) {
    // On-disk v1 order. Append nothing without incrementing the format version.
    visit(p.size); visit(p.hardness); visit(p.opacity); visit(p.flow);
    visit(p.spacing); visit(p.smoothing); visit(p.smudgeStrength);
    for (auto& value : p.color) visit(value);
    auto& d = p.dynamics;
    for (auto& value : d.sizeCurve) visit(value);
    for (auto& value : d.opacityCurve) visit(value);
    for (auto& value : d.flowCurve) visit(value);
    visit(d.taperStart); visit(d.taperEnd); visit(d.taperFloor); visit(d.angle); visit(d.jitterSize);
    visit(d.jitterOpacity); visit(d.jitterAngle); visit(d.grainScale); visit(d.grainDepth);
}

class Writer {
public:
    void Word(std::uint32_t value) {
        for (unsigned i = 0; i != 32; i += 8) bytes.push_back(static_cast<unsigned char>(value >> i));
    }
    void String(std::string_view value) {
        Word(static_cast<std::uint32_t>(value.size()));
        bytes.insert(bytes.end(), value.begin(), value.end());
    }
    void Texture(const std::shared_ptr<const BrushTipTexture>& texture) {
        Word(texture ? texture->Width() : 0);
        Word(texture ? texture->Height() : 0);
        if (!texture) return;
        const auto samples = texture->Samples();
        bytes.insert(bytes.end(), samples.begin(), samples.end());
    }
    Data bytes{Magic.begin(), Magic.end()};
};

class Reader {
public:
    explicit Reader(std::span<const unsigned char> bytes) : m_Bytes(bytes) {}
    std::span<const unsigned char> Take(std::size_t length) {
        Require(length <= m_Bytes.size(), "Truncated brush preset.");
        const auto field = m_Bytes.first(length);
        m_Bytes = m_Bytes.subspan(length);
        return field;
    }
    std::uint32_t Word() {
        const auto bytes = Take(4);
        std::uint32_t value = 0;
        for (unsigned i = 0; i < 4; ++i) value |= std::uint32_t(bytes[i]) << (8 * i);
        return value;
    }
    std::string String(std::uint32_t maximum) {
        const auto length = Word();
        Require(length <= maximum, "Brush preset text field is too long.");
        const auto bytes = Take(length);
        return {bytes.begin(), bytes.end()};
    }
    std::shared_ptr<const BrushTipTexture> Texture() {
        const auto width = Word();
        const auto height = Word();
        if (!width && !height) return {};
        Require(width > 0 && height > 0 && width <= BrushTipTexture::MaxSide && height <= BrushTipTexture::MaxSide,
            "Invalid embedded brush texture dimensions.");
        const auto bytes = Take(std::size_t(width) * height);
        return BrushTipTexture::FromCoverage(static_cast<int>(width), static_cast<int>(height),
            {bytes.begin(), bytes.end()});
    }
    bool Done() const { return m_Bytes.empty(); }
private:
    std::span<const unsigned char> m_Bytes;
};

BrushDefinition Preset(const char* id, const char* name, const char* family, float size,
                       float hardness, float opacity, float flow, float spacing) {
    BrushDefinition brush{id, name, family, {}, false};
    auto& p = brush.params;
    p.size = size; p.hardness = hardness; p.opacity = opacity; p.flow = flow; p.spacing = spacing;
    return brush;
}

std::array<BrushDefinition, 12> MakePresets() {
    auto fine = Preset("fine-liner", "Fine Liner", "Ink", 4, .97f, 1, 1, .12f);
    fine.params.pressureSize = fine.params.pressureOpacity = false;
    fine.params.dynamics.deposit = BrushDeposit::EvenOpacity;

    auto tech = Preset("technical-pen", "Technical Pen", "Ink", 2.5f, 1, 1, .9f, .10f);
    tech.params.tip = BrushTip::Diamond;
    tech.params.pressureSize = tech.params.pressureOpacity = false;
    tech.params.smoothing = .38f;

    auto ink = Preset("pressure-ink", "Pressure Ink", "Ink", 17, .89f, 1, .95f, .075f);
    ink.params.dynamics.sizeCurve = {.08f, .21f, .54f, 1};
    ink.params.dynamics.taperStart = 13; ink.params.dynamics.taperEnd = 24;

    auto pepper = Preset("pepper-shader", "Pepper Shader", "Shading", 11, .83f, .9f, .71f, .94f);
    pepper.params.tipTexture = BuiltInBrushTipTexture(BrushTexturePreset::Grain);
    pepper.params.dynamics.jitterSize = .72f; pepper.params.dynamics.jitterOpacity = .64f;
    pepper.params.dynamics.seed = 0x7bfe26adu;

    auto whip = Preset("whip-shader", "Whip Shader", "Shading", 26, .30f, .75f, .53f, .19f);
    whip.params.dynamics.taperEnd = 47; whip.params.dynamics.taperFloor = .03f;
    whip.params.dynamics.pressureFlow = true;
    whip.params.dynamics.flowCurve = {.08f, .20f, .54f, 1};

    auto air = Preset("soft-airbrush", "Soft Airbrush", "Shading", 105, .03f, .38f, .17f, .065f);
    air.params.pressureSize = false;
    air.params.dynamics.deposit = BrushDeposit::EvenOpacity;

    const auto grain = BuiltInBrushTipTexture(BrushTexturePreset::Grain);
    const auto dry = BuiltInBrushTipTexture(BrushTexturePreset::Dry);
    auto pencil = Preset("graphite-hb", "Graphite HB", "Texture", 9, .58f, .84f, .42f, .16f);
    pencil.params.tipTexture = grain;
    pencil.params.dynamics.grainTexture = grain; pencil.params.dynamics.grainScale = 21;
    pencil.params.dynamics.grainDepth = .69f;

    auto charcoal = Preset("charcoal", "Charcoal", "Texture", 44, .38f, .87f, .56f, .18f);
    charcoal.params.tipTexture = dry;
    charcoal.params.dynamics.grainTexture = grain; charcoal.params.dynamics.grainScale = 38;
    charcoal.params.dynamics.grainDepth = .89f; charcoal.params.dynamics.jitterAngle = 24;
    charcoal.params.dynamics.seed = 0xc108067au;

    auto bristle = Preset("dry-bristle", "Dry Bristle", "Texture", 31, .81f, .83f, .73f, .21f);
    bristle.params.tipTexture = dry;
    bristle.params.dynamics.followDirection = true; bristle.params.dynamics.angle = 12;
    bristle.params.dynamics.jitterAngle = 7; bristle.params.dynamics.jitterOpacity = .26f;
    bristle.params.dynamics.seed = 0x1b78799eu;

    auto blender = Preset("soft-blender", "Soft Blender", "Blend", 63, .14f, .63f, .77f, .10f);
    blender.params.smudge = true; blender.params.smudgeStrength = .48f;
    blender.params.pressureSize = false;

    auto textureBlend = Preset("texture-blender", "Texture Blender", "Blend", 36, .63f, .73f, .78f, .17f);
    textureBlend.params.smudge = true; textureBlend.params.smudgeStrength = .71f;
    textureBlend.params.tipTexture = dry;
    textureBlend.params.dynamics.grainTexture = grain; textureBlend.params.dynamics.grainScale = 31;
    textureBlend.params.dynamics.grainDepth = .73f;

    auto visible = Preset("visible-layer-blend", "Visible-Layer Blend", "Blend", 49, .37f, .61f, .84f, .12f);
    visible.params.smudge = true; visible.params.smudgeStrength = .61f;
    visible.smudgeVisible = true;
    return {fine, tech, ink, pepper, whip, air, pencil, charcoal, bristle, blender, textureBlend, visible};
}
} // namespace

std::span<const BrushDefinition> BuiltinBrushes() {
    static const auto brushes = MakePresets();
    return brushes;
}

const BrushDefinition* FindBuiltinBrush(std::string_view id) {
    const auto brushes = BuiltinBrushes();
    const auto match = std::ranges::find_if(brushes, [id](const auto& brush) { return brush.id == id; });
    return match == brushes.end() ? nullptr : &*match;
}

bool SaveBrush(const std::filesystem::path& path, const BrushDefinition& brush, std::string& error, bool replace) {
    try {
        Require(HasBrushExtension(path), "Use the .gbrush extension for brush presets.");
        Require(Valid(brush), "Invalid brush name, ID, family, or dynamics settings.");
        Writer out;
        out.Word(FormatVersion);
        out.String(brush.id); out.String(brush.name); out.String(brush.family);
        const auto& p = brush.params;
        const auto& d = p.dynamics;
        out.Word((p.erase ? 1u : 0u) | (p.pressureSize ? 2u : 0u) | (p.pressureOpacity ? 4u : 0u) |
            (p.smudge ? 8u : 0u) | (brush.smudgeVisible ? 16u : 0u) |
            (d.pressureFlow ? 32u : 0u) | (d.followDirection ? 64u : 0u));
        out.Word(static_cast<std::uint32_t>(p.tip));
        out.Word(static_cast<std::uint32_t>(d.deposit));
        out.Word(d.seed);
        VisitFloats(p, [&](const float& value) { out.Word(std::bit_cast<std::uint32_t>(value)); });
        out.Texture(p.tipTexture); out.Texture(d.grainTexture);
        Require(out.bytes.size() <= MaxArchive, "Brush preset is too large.");
        const StagedFile staged(path);
        std::ofstream file(staged.Temporary(), std::ios::binary);
        file.write(reinterpret_cast<const char*>(out.bytes.data()), static_cast<std::streamsize>(out.bytes.size()));
        file.close();
        Require(bool(file), "Could not write brush preset.");
        staged.Publish(replace);
        error.clear();
        return true;
    } catch (const std::exception& failure) {
        error = failure.what();
        return false;
    }
}

std::optional<BrushDefinition> LoadBrush(const std::filesystem::path& path, std::string& error) {
    try {
        Require(HasBrushExtension(path), "Use a .gbrush brush preset.");
        std::error_code ec;
        Require(std::filesystem::is_regular_file(path, ec) && !ec, "Choose an existing .gbrush file.");
        const auto size = std::filesystem::file_size(path, ec);
        Require(!ec && size > 0 && size <= MaxArchive, "Brush preset has an invalid file size.");
        Data bytes(static_cast<std::size_t>(size));
        std::ifstream file(path, std::ios::binary);
        Require(bool(file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) &&
            file.peek() == std::char_traits<char>::eof(), "Could not read the brush preset.");
        Reader in(bytes);
        Require(std::ranges::equal(in.Take(Magic.size()), Magic), "Not a Graphite brush preset.");
        Require(in.Word() == FormatVersion, "Unsupported .gbrush format version.");
        BrushDefinition brush;
        brush.id = in.String(MaxId); brush.name = in.String(MaxText); brush.family = in.String(MaxText);
        auto& p = brush.params;
        auto& d = p.dynamics;
        const auto flags = in.Word();
        Require(!(flags & ~KnownFlags), "Unknown brush preset flags.");
        p.erase = flags & 1u; p.pressureSize = flags & 2u; p.pressureOpacity = flags & 4u;
        p.smudge = flags & 8u; brush.smudgeVisible = flags & 16u;
        d.pressureFlow = flags & 32u; d.followDirection = flags & 64u;
        const auto tip = in.Word();
        const auto deposit = in.Word();
        Require(tip <= static_cast<unsigned>(BrushTip::Diamond) &&
            deposit <= static_cast<unsigned>(BrushDeposit::EvenOpacity), "Unknown brush preset mode.");
        p.tip = static_cast<BrushTip>(tip);
        d.deposit = static_cast<BrushDeposit>(deposit);
        d.seed = in.Word();
        VisitFloats(p, [&](float& value) { value = std::bit_cast<float>(in.Word()); });
        Require(Valid(brush), "Invalid brush name, ID, family, or dynamics settings.");
        p.tipTexture = in.Texture(); d.grainTexture = in.Texture();
        Require(in.Done(), "Brush preset has unexpected trailing data.");
        error.clear();
        return brush;
    } catch (const std::exception& failure) {
        error = failure.what();
        return {};
    }
}

} // namespace core
