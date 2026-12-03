#include "core/BrushEngine.h"
#include "core/BrushTipTexture.h"
#include "core/DocumentCommands.h"

#include <array>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace core;

namespace {
void Check(bool condition, const char* description) {
    if (!condition) throw std::runtime_error(description);
}
auto Make() { return Document::Create("Dynamics", 48, 24, {0, 0, 0, 0}); }
const Bytes& Pixels(const Document& doc) { return doc.layers.Selected()->image->Pixels(); }
unsigned char Alpha(const Document& doc, int x, int y) { return Pixels(doc)[(y * 48 + x) * 4 + 3]; }
void Dab(Document& doc, const BrushParams& params, float x, float y, float force = 1.0f) {
    BrushEngine engine;
    Check(engine.Begin(doc, params, x, y, force), "begin dab");
    engine.End();
}
void Line(Document& doc, const BrushParams& params, bool cancel = false) {
    BrushEngine engine;
    Check(engine.Begin(doc, params, 2.5f, 12.5f), "begin line");
    engine.Continue(18.5f, 12.5f);
    engine.Continue(38.5f, 12.5f);
    engine.End(cancel);
}

void IndependentPressure() {
    auto doc = Make();
    BrushParams params;
    params.size = 10;
    params.hardness = 1;
    params.dynamics.sizeCurve = {.5f, .5f, .5f, .5f};
    params.dynamics.opacityCurve = {.8f, .8f, .8f, .8f};
    params.dynamics.flowCurve = {.5f, .5f, .5f, .5f};
    params.dynamics.pressureFlow = true;
    Dab(*doc, params, 10.5f, 10.5f, .2f);
    Check(Alpha(*doc, 10, 10) == 102 && Alpha(*doc, 12, 10) == 102 &&
          Alpha(*doc, 13, 10) == 0, "independent size, opacity and flow curves");
    params.dynamics.pressureFlow = false;
    Dab(*doc, params, 30.5f, 10.5f, .2f);
    Check(Alpha(*doc, 30, 10) == 204, "flow pressure has its own enable flag");
    auto bounded = params.dynamics;
    bounded.sizeCurve = {std::numeric_limits<float>::quiet_NaN(), -1, 2, .5f};
    bounded.grainScale = 0;
    bounded.taperEnd = 3000;
    bounded = NormalizeBrushDynamics(bounded);
    Check(bounded.sizeCurve == PressureCurve{0, 0, 1, .5f} && bounded.grainScale == 1 &&
          bounded.taperEnd == 2048, "document motor defensively bounds malformed dynamics");
}

void NonAccumulatingMode() {
    auto build = Make(), even = Make(), canceled = Make();
    BrushParams params;
    params.size = 8;
    params.hardness = 1;
    params.opacity = .5f;
    params.spacing = .12f;
    Line(*build, params);
    params.dynamics.deposit = BrushDeposit::EvenOpacity;
    Line(*even, params);
    Check(Alpha(*build, 24, 12) > 200 && Alpha(*even, 24, 12) == 127 &&
          Alpha(*even, 3, 12) == 127, "even opacity uses the strongest dab against the original pixel");
    Line(*canceled, params, true);
    Check(Alpha(*canceled, 24, 12) == 0 && !canceled->history.CanUndo(), "cancel discards even stroke");
    Check(even->history.CurrentIndex() == 1 && even->history.Undo(even->layers) &&
          Alpha(*even, 24, 12) == 0 && even->history.Redo(even->layers) &&
          Alpha(*even, 24, 12) == 127, "one undo for whole even opacity stroke");

    auto mask = Make();
    Check(commands::AddMask(*mask), "editable white layer mask");
    params.color = {0,0,0,1};
    Line(*mask, params);
    Check(mask->layers.Selected()->mask->Pixels()[12 * 48 + 24] == 127,
          "even opacity applies consistently to mask coverage");
}

void TaperAndCancel() {
    auto doc = Make(), canceled = Make();
    BrushParams params;
    params.size = 1;
    params.hardness = 1;
    params.spacing = 1;
    params.dynamics.taperStart = 6;
    params.dynamics.taperEnd = 8;
    params.dynamics.taperFloor = .2f;
    Line(*doc, params);
    Check(Alpha(*doc, 2, 12) <= 51 && Alpha(*doc, 6, 12) < Alpha(*doc, 11, 12) &&
          Alpha(*doc, 11, 12) == 255, "start taper ramps in document pixels");
    Check(Alpha(*doc, 28, 12) == 255 && Alpha(*doc, 35, 12) < 210 &&
          Alpha(*doc, 38, 12) <= 51 && Alpha(*doc, 38, 12) > 0,
          "finish tapers the real completed tail to the configured floor");
    Line(*canceled, params, true);
    Check(Alpha(*canceled, 35, 12) == 0 && !canceled->history.CanUndo(), "cancel restores tapered stroke");
    auto shortEnd = Make();
    params.spacing = 2;
    BrushEngine engine;
    Check(engine.Begin(*shortEnd, params, 2.5f, 12.5f), "start irregular spacing taper");
    engine.Continue(11.5f, 12.5f);
    engine.End();
    Check(Alpha(*shortEnd, 11, 12) == 51 && Alpha(*shortEnd, 10, 12) > 51,
          "taper release emits the end point when it falls between scheduled dabs");
    auto transformed = Make();
    Check(commands::SetLayerTransform(*transformed, transformed->layers.Selected()->id, 0, 0,
                                      {2, 1, 0, 0, 0}), "double layer x scale");
    params.spacing = 2.0f;
    Line(*transformed, params);
    Check(Alpha(*transformed, 5, 12) == 255,
          "physical taper distance uses scaled document space rather than local length");
}

void OrientationAndSeed() {
    auto fixed = Make(), rotated = Make(), following = Make();
    BrushParams params;
    params.size = 8;
    params.hardness = 1;
    params.tip = BrushTip::Square;
    params.tipTexture = BrushTipTexture::FromCoverage(3,3,{255,255,255,255,255,255,0,0,0});
    Check(bool(params.tipTexture), "asymmetric source tip");
    Dab(*fixed, params, 12.5f, 12.5f);
    params.dynamics.angle = 90;
    Dab(*rotated, params, 12.5f, 12.5f);
    Check(Alpha(*fixed, 12, 9) > Alpha(*fixed, 12, 15) &&
          Alpha(*rotated, 15, 12) > Alpha(*rotated, 9, 12),
          "clockwise angle rotates from tip space");
    params.dynamics.angle = 0;
    params.dynamics.followDirection = true;
    BrushEngine engine;
    Check(engine.Begin(*following, params, 14.5f, 6.5f), "directional start");
    engine.Continue(14.5f, 20.5f);
    engine.End();
    Check(Alpha(*following, 17, 8) > Alpha(*following, 11, 8), "first and subsequent dabs track tangent");

    auto first = Make(), second = Make(), third = Make();
    params.dynamics.jitterSize = .6f;
    params.dynamics.jitterOpacity = .8f;
    params.dynamics.jitterAngle = 35;
    params.dynamics.seed = 125;
    Line(*first, params);
    Line(*second, params);
    ++params.dynamics.seed;
    Line(*third, params);
    Check(Pixels(*first) == Pixels(*second) && Pixels(*first) != Pixels(*third),
          "jitter is deterministic and seed dependent");
}

void FixedGrain() {
    auto first = Make(), second = Make(), plain = Make(), transformed = Make();
    BrushParams params;
    params.size = 16;
    params.hardness = 1;
    params.tip = BrushTip::Square;
    params.dynamics.grainTexture = BrushTipTexture::FromCoverage(2,2,{0,255,0,255});
    params.dynamics.grainDepth = 1;
    params.dynamics.grainScale = 8;
    Dab(*first, params, 12.5f, 12.5f);
    Dab(*second, params, 16.5f, 12.5f);
    Check(Alpha(*first, 13, 12) == Alpha(*second, 13, 12) &&
          Alpha(*first, 13, 12) != Alpha(*first, 14, 12),
          "grain repeats at fixed canvas coordinates independent of dab origin");
    Check(commands::SetLayerTransform(*transformed, transformed->layers.Selected()->id, 3, 0, {}),
          "translate target for fixed grain");
    Dab(*transformed, params, 12.5f, 12.5f);
    Check(Alpha(*first, 13, 12) == Alpha(*transformed, 10, 12),
          "grain stays anchored across target translation");
    params.dynamics.grainDepth = 0;
    Dab(*plain, params, 12.5f, 12.5f);
    Check(Alpha(*plain, 13, 12) == 255, "grain can be neutralized without deleting the texture");
}
}

int main() {
    try {
        IndependentPressure();
        NonAccumulatingMode();
        TaperAndCancel();
        OrientationAndSeed();
        FixedGrain();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
