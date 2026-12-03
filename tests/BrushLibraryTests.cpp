#include "core/BrushLibrary.h"
#include "core/BrushTipTexture.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>

namespace {
using namespace core;

void Check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

struct Temp {
    std::filesystem::path path = std::filesystem::temp_directory_path() /
        ("graphite-brush-library-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Temp() { Check(std::filesystem::create_directory(path), "could not create test folder"); }
    ~Temp() { std::error_code ignored; std::filesystem::remove_all(path, ignored); }
};

std::vector<unsigned char> Read(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}
void Write(const std::filesystem::path& path, const std::vector<unsigned char>& bytes) {
    std::ofstream output(path, std::ios::binary);
    output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    Check(bool(output), "failed to create invalid test file");
}

void Library(const Temp& temp) {
    std::set<std::string> ids;
    std::map<std::string, int> families;
    const auto brushes = BuiltinBrushes();
    Check(brushes.size() == 12, "expected twelve original presets");
    std::string error;
    std::vector<std::vector<unsigned char>> serializations;
    for (const auto& b : brushes) {
        Check(ids.insert(b.id).second && FindBuiltinBrush(b.id) == &b, "preset IDs must be stable and unique");
        ++families[b.family];
        const auto path = temp.path / (b.id + ".gbrush");
        Check(SaveBrush(path, b, error) && error.empty() && bool(LoadBrush(path, error)), "preset archive round-trip");
        // The IDs/names vary, but this assertion compares only the behavior payload.
        const auto bytes = Read(path);
        const auto textBytes = b.id.size() + b.name.size() + b.family.size();
        const auto offset = 12 + 3 * 4 + textBytes;
        Check(bytes.size() > offset, "archive has a brush behavior payload");
        const std::vector<unsigned char> recipe(bytes.begin() + static_cast<std::ptrdiff_t>(offset), bytes.end());
        Check(std::none_of(serializations.begin(), serializations.end(), [&](const auto& other) { return recipe == other; }),
            "presets need distinct paint or blending behavior");
        serializations.push_back(recipe);
    }
    Check(families.size() == 4 && std::all_of(families.begin(), families.end(), [](const auto& item) {
        return item.second == 3;
    }), "expected four families of three");
    Check(!FindBuiltinBrush("not-a-preset"), "unknown preset should not resolve");
}

void RenderedSwatches() {
    constexpr int width = 160, height = 120;
    std::vector<Bytes> inkSwatches, blendSwatches;
    for (const auto& brush : BuiltinBrushes()) {
        auto doc = Document::Create("brush swatch", width, height, {0, 0, 0, 0});
        Check(bool(doc), "create swatch document");
        auto params = brush.params;
        auto& layer = *doc->layers.Selected();
        if (params.smudge) {
            const auto populate = [](Bytes& pixels, unsigned hue) {
                for (int y = 0; y < height; ++y) {
                    for (int x = 0; x < width; ++x) {
                        const auto at = (std::size_t(y) * width + x) * 4;
                        pixels[at] = x < width / 2 ? 242 : 24;
                        pixels[at + 1] = static_cast<unsigned char>(hue);
                        pixels[at + 2] = x < width / 2 ? 48 : 215;
                        pixels[at + 3] = 255;
                    }
                }
            };
            populate(layer.image->Pixels(), 61);
            layer.image->Changed({0, 0, width, height});
            if (brush.smudgeVisible) {
                auto composite = std::make_shared<SmudgeSource>();
                composite->bounds = {0, 0, width, height};
                composite->rgba.resize(width * height * 4);
                populate(composite->rgba, 138);
                params.smudgeSource = std::move(composite);
            }
        }
        const auto before = layer.image->Pixels();
        BrushEngine engine;
        Check(engine.Begin(*doc, params, 32, 72, .38f), "start original preset swatch");
        engine.Continue(55, 62, .69f);
        engine.Continue(88, 50, 1.0f);
        engine.Continue(127, 38, .62f);
        engine.End();
        const auto& result = layer.image->Pixels();
        Check(result != before, "builtin produces a visible change");
        auto& group = params.smudge ? blendSwatches : inkSwatches;
        Check(std::none_of(group.begin(), group.end(), [&](const auto& other) { return result == other; }),
            "builtin brushes render distinct swatches");
        group.push_back(result);
    }
}

void ExactRoundTrip(const Temp& temp) {
    BrushDefinition source{"pressure-pencil", "İnce kalem", "Custom brushes", {}, false};
    auto& p = source.params;
    p.size = 23.625f;
    p.hardness = .37f;
    p.opacity = .74f;
    p.color = {.19f, .26f, .72f, .35f};
    p.tip = BrushTip::Diamond;
    p.flow = .46f;
    p.spacing = .53f;
    p.smoothing = .29f;
    p.pressureOpacity = false;
    p.smudge = true;
    p.smudgeStrength = .32f;
    p.smudgeSource = std::make_shared<SmudgeSource>(SmudgeSource{{0, 0, 1, 1}, {11, 22, 33, 44}});
    p.tipTexture = BrushTipTexture::FromCoverage(3, 2, {0, 24, 98, 107, 202, 255});
    auto& d = p.dynamics;
    d.sizeCurve = {0, .25f, .62f, .9f};
    d.opacityCurve = {.14f, .24f, .79f, 1.f};
    d.flowCurve = {.11f, .35f, .56f, .95f};
    d.pressureFlow = true;
    d.taperStart = 113.0f;
    d.taperEnd = 72.0f;
    d.taperFloor = .25f;
    d.angle = -61.5f;
    d.followDirection = true;
    d.jitterSize = .62f;
    d.jitterOpacity = .78f;
    d.jitterAngle = 38.25f;
    d.seed = 0xfedcba98u;
    d.grainTexture = BrushTipTexture::FromCoverage(2, 3, {99, 101, 1, 0, 243, 55});
    d.grainScale = 47.5f;
    d.grainDepth = .82f;
    d.deposit = BrushDeposit::EvenOpacity;
    source.smudgeVisible = true;

    std::string error;
    const auto firstPath = temp.path / "first.gbrush";
    const auto nextPath = temp.path / "next.gbrush";
    Check(SaveBrush(firstPath, source, error), "save custom brush");
    auto loaded = LoadBrush(firstPath, error);
    Check(bool(loaded) && error.empty(), "load custom brush");
    Check(loaded->id == source.id && loaded->name == source.name && loaded->family == source.family &&
        loaded->smudgeVisible && !loaded->params.smudgeSource, "metadata preserved but runtime smudge source omitted");
    Check(loaded->params.tipTexture && loaded->params.dynamics.grainTexture &&
        loaded->params.tipTexture->Width() == 3 && loaded->params.dynamics.grainTexture->Height() == 3 &&
        std::ranges::equal(loaded->params.tipTexture->Samples(), p.tipTexture->Samples()) &&
        std::ranges::equal(loaded->params.dynamics.grainTexture->Samples(), d.grainTexture->Samples()),
        "custom assets round-trip byte-for-byte");
    Check(loaded->params.dynamics.seed == d.seed && loaded->params.dynamics.deposit == d.deposit &&
        loaded->params.dynamics.followDirection && loaded->params.dynamics.grainScale == d.grainScale &&
        loaded->params.dynamics.sizeCurve == d.sizeCurve && loaded->params.smudge &&
        loaded->params.smudgeStrength == p.smudgeStrength && loaded->params.color == p.color,
        "new dynamics preserve parameters");
    Check(SaveBrush(nextPath, *loaded, error) && Read(firstPath) == Read(nextPath), "canonical round-trip");
    auto withoutRuntime = source;
    withoutRuntime.params.smudgeSource.reset();
    Check(SaveBrush(nextPath, withoutRuntime, error, true) && Read(firstPath) == Read(nextPath),
        "original runtime source was never serialized");

    const auto before = Read(firstPath);
    source.name = "Replacement";
    Check(!SaveBrush(firstPath, source, error) && !error.empty() && Read(firstPath) == before,
        "no overwrite by default, old file remains unchanged");
    Check(SaveBrush(firstPath, source, error, true) && LoadBrush(firstPath, error)->name == "Replacement",
        "explicit overwrite works");
}

void InvalidFiles(const Temp& temp) {
    const auto path = temp.path / "bad.gbrush";
    const auto valid = *FindBuiltinBrush("fine-liner");
    std::string error;
    Check(SaveBrush(path, valid, error), "seed format validation");
    const auto encoded = Read(path);
    auto version = encoded;
    version[8] = 2;
    Write(path, version);
    Check(!LoadBrush(path, error), "unsupported version rejected");
    auto truncated = encoded;
    truncated.pop_back();
    Write(path, truncated);
    Check(!LoadBrush(path, error), "truncation rejected");
    auto appended = encoded;
    appended.push_back(0);
    Write(path, appended);
    Check(!LoadBrush(path, error), "trailing payload rejected");
    auto oversized = encoded;
    std::fill_n(oversized.begin() + 12, 4, 0xff);
    Write(path, oversized);
    Check(!LoadBrush(path, error), "untrusted length rejected");
    auto bounds = valid;
    bounds.params.dynamics.angle = std::numeric_limits<float>::infinity();
    Check(!SaveBrush(path, bounds, error, true) && Read(path) == oversized, "nonfinite data rejected before overwrite");
    bounds = valid;
    bounds.id = "../not-safe";
    Check(!SaveBrush(path, bounds, error, true), "malformed ID rejected");
    bounds = valid;
    bounds.family = std::string(1, char(0xff));
    Check(!SaveBrush(path, bounds, error, true), "malformed UTF-8 rejected");
}
} // namespace

int main() {
    try {
        Temp temp;
        Library(temp);
        RenderedSwatches();
        ExactRoundTrip(temp);
        InvalidFiles(temp);
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return 1;
    }
}
