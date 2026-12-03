#include "EditorHost.h"
#include "ProtocolArguments.h"
#include "core/BrushEngine.h"
#include "core/BrushLibrary.h"
#include "core/BrushPath.h"
#include "core/BrushTipTexture.h"
#include "core/DocumentCommands.h"
#include "core/Gradient.h"
#include "core/RasterPaint.h"
#include "render2d/VisibleSmudge.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace agent {
namespace {
using namespace protocol;

std::array<float, 4> PaintColor(const Json& color) {
    Require(color.is_array() && color.size() == 4, "Color must be [r,g,b,a].");
    return {Number(color[0], 0, 1), Number(color[1], 0, 1), Number(color[2], 0, 1), Number(color[3], 0, 1)};
}

std::array<float, 2> PaintPoint(const Json& point) {
    constexpr auto limit = core::commands::BrushPathCoordinateLimit;
    Require(point.is_array() && point.size() == 2, "Point must be [x,y].");
    return {Number(point[0], -limit, limit), Number(point[1], -limit, limit)};
}

core::BrushParams PaintBrush(const Json& edit, core::BrushParams brush) {
    if (edit.contains("size")) brush.size = Number(edit.at("size"), 1, 500);
    if (edit.contains("hardness")) brush.hardness = Number(edit.at("hardness"), 0, 1);
    if (edit.contains("opacity")) brush.opacity = Number(edit.at("opacity"), 0, 1);
    if (edit.contains("erase")) brush.erase = edit.at("erase").get<bool>();
    if (edit.contains("pressure_size")) brush.pressureSize = edit.at("pressure_size").get<bool>();
    if (edit.contains("pressure_opacity")) brush.pressureOpacity = edit.at("pressure_opacity").get<bool>();
    if (edit.contains("flow")) brush.flow = Number(edit.at("flow"), 0, 1);
    if (edit.contains("spacing")) brush.spacing = Number(edit.at("spacing"), core::BrushMinSpacing, core::BrushMaxSpacing);
    if (edit.contains("smoothing")) brush.smoothing = Number(edit.at("smoothing"), 0, 1);
    if (edit.contains("tip")) {
        const auto tip = String(edit.at("tip"), 16);
        if (tip == "round") brush.tip = core::BrushTip::Round;
        else if (tip == "square") brush.tip = core::BrushTip::Square;
        else if (tip == "diamond") brush.tip = core::BrushTip::Diamond;
        else Require(false, "Unknown brush tip.");
    }
    if (edit.contains("color")) brush.color = PaintColor(edit.at("color"));
    return brush;
}

void ReadDynamics(core::BrushDynamics& out, const Json& values) {
    Fields(values, {"size_curve", "opacity_curve", "flow_curve", "pressure_flow", "taper_start", "taper_end",
        "taper_floor", "angle", "follow_direction", "jitter_size", "jitter_opacity", "jitter_angle", "seed",
        "grain_scale", "grain_depth", "deposit"});
    const auto curve = [&](const char* key, core::PressureCurve& dest) {
        if (!values.contains(key)) return;
        const auto& points = values.at(key);
        Require(points.is_array() && points.size() == dest.size(), "A pressure curve needs four response values.");
        for (std::size_t i = 0; i < dest.size(); ++i) dest[i] = Number(points[i], 0, 1);
    };
    curve("size_curve", out.sizeCurve);
    curve("opacity_curve", out.opacityCurve);
    curve("flow_curve", out.flowCurve);
    if (values.contains("flow_curve")) out.pressureFlow = true;
    if (values.contains("pressure_flow")) {
        Require(values.at("pressure_flow").is_boolean(), "pressure_flow must be a boolean.");
        out.pressureFlow = values.at("pressure_flow").get<bool>();
    }
    if (values.contains("follow_direction")) {
        Require(values.at("follow_direction").is_boolean(), "follow_direction must be a boolean.");
        out.followDirection = values.at("follow_direction").get<bool>();
    }
    const auto number = [&](const char* key, float& field, float min, float max) {
        if (values.contains(key)) field = Number(values.at(key), min, max);
    };
    number("taper_start", out.taperStart, 0, 2048);
    number("taper_end", out.taperEnd, 0, 2048);
    number("taper_floor", out.taperFloor, 0, 1);
    number("angle", out.angle, -180, 180);
    number("jitter_size", out.jitterSize, 0, 1);
    number("jitter_opacity", out.jitterOpacity, 0, 1);
    number("jitter_angle", out.jitterAngle, 0, 180);
    number("grain_scale", out.grainScale, 1, 4096);
    number("grain_depth", out.grainDepth, 0, 1);
    if (values.contains("seed")) {
        const auto seed = Identifier(values.at("seed"), true);
        Require(seed <= std::numeric_limits<std::uint32_t>::max(), "Seed must be an unsigned 32-bit integer.");
        out.seed = static_cast<std::uint32_t>(seed);
    }
    if (values.contains("deposit")) {
        const auto type = String(values.at("deposit"), 20);
        Require(type == "build_up" || type == "even_opacity", "Unknown paint deposition mode.");
        out.deposit = type == "build_up" ? core::BrushDeposit::BuildUp : core::BrushDeposit::EvenOpacity;
    }
}
} // namespace

bool EditorHost::EditPaint(core::Document& doc, const Json& edit, core::Layer& layer,
                           const std::string& operation) {
    using namespace core::commands;
    auto& stack = doc.layers;
    const auto target = edit.contains("target") ? String(edit.at("target"), 16) :
        stack.EditingMask() && stack.Selected() == &layer ? "mask" : "pixels";
    Require(target == "pixels" || target == "mask", "Unknown layer target.");
    Require(target != "mask" || layer.mask, "Layer does not have a mask.");
    stack.Select(layer.id, target == "mask");
    if (operation == "layer.select") {
        Fields(edit, {"op", "layer_id", "target"});
        return true;
    }
    if (operation == "selection.clear_pixels") {
        Fields(edit, {"op", "layer_id", "target"});
        return ClearSelectionPixels(doc);
    }
    if (operation == "selection.fill") {
        Fields(edit, {"op", "layer_id", "target", "color"});
        Require(!doc.selection.Empty(), "Fill requires a selection.");
        return FillSelection(doc, PaintColor(Field(edit, "color")));
    }
    if (operation == "paint.gradient") {
        Fields(edit, {"op", "layer_id", "target", "kind", "start", "end", "start_color", "end_color"});
        const auto kind = String(Field(edit, "kind"), 16);
        Require(kind == "linear" || kind == "radial", "Use a linear or radial gradient.");
        const auto start = PaintPoint(Field(edit, "start")), end = PaintPoint(Field(edit, "end"));
        const Gradient gradient{kind == "linear" ? GradientKind::Linear : GradientKind::Radial,
            start[0], start[1], end[0], end[1],
            PaintColor(Field(edit, "start_color")), PaintColor(Field(edit, "end_color"))};
        Require(ValidGradient(gradient), "Gradient needs distinct endpoints and valid colors.");
        return ApplyGradient(doc, gradient);
    }
    bool sampleVisible = false;
    const auto readStudioBrush = [&] {
        core::BrushParams base;
        Require(!(edit.contains("preset") && edit.contains("preset_file")),
            "Use either a built-in preset ID or a preset file.");
        const auto assign = [&](const core::BrushDefinition& def) {
            if (def.params.smudge) Require(operation == "brush.smudge", "Use brush.smudge for a Smudge preset.");
            base = def.params;
            base.smudgeSource.reset();
            sampleVisible = def.smudgeVisible;
        };
        if (edit.contains("preset")) {
            const auto id = String(edit.at("preset"), 80);
            const auto* preset = core::FindBuiltinBrush(id);
            Require(preset != nullptr, "Unknown built-in brush preset: " + id);
            assign(*preset);
        }
        if (edit.contains("preset_file")) {
            Require(!m_Workspace.empty(), "Custom preset paths are only available in a standalone workspace.");
            std::string error;
            const auto file = Resolve(Json{{"path", edit.at("preset_file")}}, true);
            const auto preset = core::LoadBrush(file, error);
            Require(preset.has_value(), error, "io_error");
            assign(*preset);
        }
        auto brush = PaintBrush(edit, std::move(base));
        if (edit.contains("dynamics")) ReadDynamics(brush.dynamics, edit.at("dynamics"));
        const auto texture = [&](const char* builtIn, const char* path,
                std::shared_ptr<const core::BrushTipTexture>& destination) {
            Require(!(edit.contains(builtIn) && edit.contains(path)), "Choose a built-in texture or a custom image, not both.");
            if (edit.contains(builtIn)) {
                const auto kind = String(edit.at(builtIn), 16);
                Require(kind == "solid" || kind == "grain" || kind == "dry", "Unknown brush texture.");
                destination = kind == "solid" ? nullptr : core::BuiltInBrushTipTexture(
                    kind == "grain" ? core::BrushTexturePreset::Grain : core::BrushTexturePreset::Dry);
            } else if (edit.contains(path)) {
                Require(!m_Workspace.empty(), "Custom texture paths are only available in a standalone workspace.");
                std::string error;
                const auto file = Resolve(Json{{"path", edit.at(path)}}, true);
                destination = core::LoadBrushTipTexture(file, error);
                Require(bool(destination), error, "io_error");
            }
        };
        texture("tip_texture", "tip_image", brush.tipTexture);
        texture("grain_texture", "grain_image", brush.dynamics.grainTexture);
        return brush;
    };
    if (operation == "brush.path") {
        Fields(edit, {"op", "layer_id", "target", "points", "size", "hardness", "opacity", "color", "erase",
            "tip", "flow", "spacing", "pressure_size", "pressure_opacity", "start_pressure", "end_pressure", "tip_texture", "tip_image", "dynamics", "preset", "preset_file", "grain_texture", "grain_image"});
        BrushPath path;
        const auto& points = Field(edit, "points");
        Require(points.is_array() && points.size() == path.points.size(),
            "A cubic brush path needs four points: start, control 1, control 2, end.");
        for (std::size_t i = 0; i < path.points.size(); ++i) path.points[i] = PaintPoint(points[i]);
        if (edit.contains("start_pressure")) path.startPressure = Number(edit.at("start_pressure"), 0, 1);
        if (edit.contains("end_pressure")) path.endPressure = Number(edit.at("end_pressure"), 0, 1);
        auto brush = readStudioBrush();
        return ApplyBrushPath(doc, path, brush);
    }
    const bool smudge = operation == "brush.smudge";
    if (smudge) {
        Fields(edit, {"op", "layer_id", "target", "points", "strength", "sample", "size", "hardness", "opacity",
            "tip", "flow", "spacing", "smoothing", "pressure_size", "pressure_opacity",
            "dynamics", "preset", "preset_file", "grain_texture", "grain_image"});
    } else {
        Fields(edit, {"op", "layer_id", "target", "points", "size", "hardness", "opacity", "color", "erase",
            "tip", "flow", "spacing", "smoothing", "pressure_size", "pressure_opacity", "tip_texture", "tip_image", "dynamics", "preset", "preset_file", "grain_texture", "grain_image"});
    }
    auto brush = readStudioBrush();
    brush.smudge = smudge;
    if (smudge && edit.contains("strength")) brush.smudgeStrength = Number(edit.at("strength"), 0, 1);
    const auto& points = Field(edit, "points");
    Require(points.is_array() && !points.empty() && points.size() <= 4096, "Use 1 to 4096 brush points.");
    std::vector<std::array<float, 3>> positions;
    positions.reserve(points.size());
    float distance = 0;
    const auto mapped = core::CanvasToLayer(layer.props.x, layer.props.y, layer.props.affine);
    for (const auto& p : points) {
        Require(p.is_array() && (p.size() == 2 || p.size() == 3), "Brush points must be [x,y] or [x,y,pressure].");
        const std::array<float, 3> pos{Number(p[0], 0, static_cast<float>(stack.Width())),
            Number(p[1], 0, static_cast<float>(stack.Height())), p.size() == 3 ? Number(p[2], 0, 1) : 1.0f};
        if (!positions.empty()) {
            const auto a = mapped.Map(pos[0], pos[1]);
            const auto b = mapped.Map(positions.back()[0], positions.back()[1]);
            distance += std::hypot(a[0] - b[0], a[1] - b[1]);
        }
        positions.push_back(pos);
    }
    // Bound the extra work of spacing below the default twelve-percent interval.
    const auto spacingCost = std::max(1.0f, core::BrushDefaultSpacing / brush.spacing);
    Require(distance * brush.size * spacingCost <= (smudge ? 4'000'000.0f : 20'000'000.0f),
        "Stroke is too large. Split it into shorter strokes.");
    if (smudge && edit.contains("sample")) {
        const auto mode = String(edit.at("sample"), 24);
        Require(mode == "active_layer" || mode == "visible_layers", "Unknown smudge sample source.");
        sampleVisible = mode == "visible_layers";
    }
    if (smudge && sampleVisible) {
        Require(target != "mask", "Visible-layer sampling is not available when editing a mask.");
        Require(CanPaint(doc), "Select an editable raster layer for visible-layer sampling.");
        brush.smudgeSource = render2d::CaptureVisibleSmudge(Compositor(), stack);
        Require(bool(brush.smudgeSource), "Could not capture visible layers (limit 16 Mi-pixels).", "render_error");
    }
    core::BrushEngine engine;
    if (!engine.Begin(doc, brush, positions[0][0], positions[0][1], positions[0][2])) return false;
    for (size_t i = 1; i < positions.size(); ++i)
        engine.Continue(positions[i][0], positions[i][1], positions[i][2]);
    engine.End();
    return true;
}

} // namespace agent
