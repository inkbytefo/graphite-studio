#include "core/BrushEngine.h"
#include "X11TabletState.h"
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using gui::detail::X11TabletState;
using namespace std::chrono_literals;

constexpr Atom Pressure = 101;
constexpr Atom AlternatePressure = 102;
constexpr int Pen = 14, Eraser = 15, Mouse = 16, Touch = 17, Master = 2;
constexpr auto Epoch = X11TabletState::Clock::time_point{} + 1s;
constexpr float X = 9.5f, Y = 9.5f;

void Check(bool condition, const char* name) {
    if (!condition) throw std::runtime_error(name);
}

struct Devices {
    XIValuatorClassInfo pen{}, eraser{}, relative{};
    XITouchClassInfo touch{};
    XIAnyClassInfo* penClasses[1], *eraserClasses[1], *mouseClasses[1], *touchClasses[2];
    std::array<XIDeviceInfo, 5> devices{};

    Devices() {
        pen.type = eraser.type = relative.type = XIValuatorClass;
        pen.label = Pressure;
        eraser.label = AlternatePressure;
        relative.label = Pressure;
        pen.number = 9; // A sparse mask spans two bytes and precedes this axis.
        eraser.number = 5;
        pen.min = 256; pen.max = 4352;
        eraser.min = 0; eraser.max = 65535;
        relative.min = 0; relative.max = 1024;
        pen.mode = eraser.mode = XIModeAbsolute;
        relative.mode = XIModeRelative;
        touch.type = XITouchClass;
        penClasses[0] = reinterpret_cast<XIAnyClassInfo*>(&pen);
        eraserClasses[0] = reinterpret_cast<XIAnyClassInfo*>(&eraser);
        mouseClasses[0] = reinterpret_cast<XIAnyClassInfo*>(&relative);
        touchClasses[0] = penClasses[0];
        touchClasses[1] = reinterpret_cast<XIAnyClassInfo*>(&touch);
        Attach(0, Pen, XISlavePointer, penClasses, 1);
        Attach(1, Eraser, XIFloatingSlave, eraserClasses, 1);
        Attach(2, Mouse, XISlavePointer, mouseClasses, 1);
        Attach(3, Touch, XISlavePointer, touchClasses, 2);
        Attach(4, Master, XIMasterPointer, penClasses, 1);
    }

    void Attach(int i, int id, int usage, XIAnyClassInfo** classes, int count) {
        devices[i].deviceid = id;
        devices[i].use = usage;
        devices[i].enabled = True;
        devices[i].classes = classes;
        devices[i].num_classes = count;
    }

    void Offer(X11TabletState& state) const {
        state.SetDevices(devices.data(), static_cast<int>(devices.size()), Pressure, AlternatePressure);
    }
};

void Input(X11TabletState& state, int type, int source,
           X11TabletState::Clock::time_point when, std::optional<double> pressure = {},
           float x = X, float y = Y, bool slaveOnly = false, int button = 1) {
    std::array<unsigned char, 2> mask{0x41, 0x06}; // X, another axis, pen pressure, extra axis.
    std::array<double, 4> values{1856, 311, pressure.value_or(0.0), 65000};
    if (source == Eraser) mask = {0x61, 0}; // Pressure bit 5 is the second packed value here.
    if (source == Eraser) values[1] = pressure.value_or(0.0);
    XIRawEvent event{};
    event.evtype = type;
    event.detail = button;
    event.deviceid = slaveOnly ? source : Master;
    event.sourceid = slaveOnly ? 0 : source;
    if (pressure) event.valuators = {static_cast<int>(mask.size()), mask.data(), values.data()};
    else event.valuators = {static_cast<int>(mask.size()), mask.data(), nullptr};
    state.Read(event, x, y, when);
}

void TestClassesAndContact() {
    X11TabletState state;
    Devices fixture;
    fixture.Offer(state);
    Check(state.Available(), "Pressure-capable slave axes recognized");
    Input(state, XI_RawButtonPress, Pen, Epoch, 1280);
    Check(!state.PressureAt(X, Y, Epoch), "Inactive listener cannot publish pressure");
    state.SetListening(true);
    Input(state, XI_RawButtonPress, Mouse, Epoch, 1280);
    Input(state, XI_RawButtonPress, Touch, Epoch, 1280);
    Input(state, XI_RawButtonPress, Master, Epoch, 1280);
    Check(!state.PressureAt(X, Y, Epoch), "Relative, touch and master devices do not impersonate a pen");
    Input(state, XI_RawMotion, Pen, Epoch + 2ms, 1280);
    Check(!state.PressureAt(X, Y, Epoch + 2ms), "Pen hover is not contact");
    Input(state, XI_RawButtonPress, Pen, Epoch + 3ms, {}, X, Y, false, 3);
    Check(!state.PressureAt(X, Y, Epoch + 3ms), "Barrel button is not tip contact");
    Input(state, XI_RawButtonPress, Pen, Epoch + 4ms);
    Check(state.PressureAt(X, Y, Epoch + 4ms) == .25f, "Packed, sparse and nonzero-minimum normalization");
    Check(!state.PressureAt(X + 7, Y, Epoch + 4ms), "Pressure is bound to the current cursor");
    Input(state, XI_RawMotion, Pen, Epoch + 5ms, 9000, X + 1, Y);
    Check(state.PressureAt(X + 1, Y, Epoch + 5ms) == 1.0f, "Clamp above physical maximum");
    Input(state, XI_RawMotion, Pen, Epoch + 6ms, -50, X + 1, Y);
    Check(state.PressureAt(X + 1, Y, Epoch + 6ms) == 0.0f, "Clamp below physical minimum");
    Input(state, XI_RawMotion, Pen, Epoch + 7ms, std::numeric_limits<double>::quiet_NaN(), X + 1, Y);
    Check(state.PressureAt(X + 1, Y, Epoch + 7ms) == 0.0f, "Invalid samples cannot overwrite valid pressure");
    Input(state, XI_RawButtonRelease, Pen, Epoch + 8ms, 0, X + 1, Y);
    Check(state.PressureAt(X + 1, Y, Epoch + 8ms) == 0.0f, "Lift retains the matching frame only");
    state.AdvanceFrame();
    Check(!state.PressureAt(X + 1, Y, Epoch + 9ms), "Lift removes next-frame pressure");
    Input(state, XI_RawButtonPress, Eraser, Epoch + 10ms, 32767.5, X, Y, true);
    Check(state.PressureAt(X, Y, Epoch + 10ms) == .5f, "Slave-only id and alternate pressure atom");
    Input(state, XI_RawButtonPress, Mouse, Epoch + 11ms);
    Check(!state.PressureAt(X, Y, Epoch + 11ms), "New mouse press never inherits former pen pressure");
}

void TestFreshnessFocusAndHotplug() {
    X11TabletState state;
    Devices fixture;
    fixture.Offer(state);
    state.SetListening(true);
    Input(state, XI_RawButtonPress, Pen, Epoch, 1280);
    fixture.Offer(state);
    Check(state.PressureAt(X, Y, Epoch + 10ms) == .25f, "Equivalent capability refresh preserves contact");
    Input(state, XI_RawMotion, Pen, Epoch + 200ms, {}, X + 2, Y);
    Check(state.PressureAt(X + 2, Y, Epoch + 249ms) == .25f, "Motion without changed pressure reuses a fresh value");
    Input(state, XI_RawMotion, Pen, Epoch + 300ms, {}, X + 3, Y);
    Check(!state.PressureAt(X + 3, Y, Epoch + 300ms), "Position-only events never make old pressure fresh");
    Input(state, XI_RawMotion, Pen, Epoch + 310ms, 2304, X + 4, Y);
    Check(state.PressureAt(X + 4, Y, Epoch + 310ms) == .5f, "A new hardware sample resumes pressure");
    state.SetListening(false);
    Input(state, XI_RawButtonPress, Pen, Epoch + 320ms, 1280);
    Check(!state.PressureAt(X, Y, Epoch + 320ms), "Focus loss clears and blocks pressure");
    state.SetListening(true);
    Input(state, XI_RawMotion, Pen, Epoch + 325ms, 1280);
    Check(!state.PressureAt(X, Y, Epoch + 325ms), "Focus regain requires a new contact");
    Input(state, XI_RawButtonPress, Pen, Epoch + 330ms, 1280);
    Check(state.PressureAt(X, Y, Epoch + 330ms) == .25f, "New focused pen press routes");
    fixture.devices[0].enabled = False;
    fixture.eraser.max = fixture.eraser.min;
    fixture.Offer(state);
    Check(!state.Available() && !state.PressureAt(X, Y, Epoch + 331ms), "Disconnect and invalid zero-span axes remove capability");
}

void TestBrushRouting() {
    X11TabletState state;
    Devices fixture;
    fixture.Offer(state);
    state.SetListening(true);
    Input(state, XI_RawButtonPress, Pen, Epoch, 1280);
    auto doc = core::Document::Create("XInput2 brush routing", 40, 24, {0, 0, 0, 0});
    core::BrushParams params;
    params.size = 12;
    params.hardness = 1;
    core::BrushEngine brush;
    Check(brush.Begin(*doc, params, X, Y, state.PressureAt(X, Y, Epoch).value_or(1.0f)), "Route decoded pressure to brush");
    brush.End();
    Input(state, XI_RawButtonPress, Mouse, Epoch + 1ms, {}, 26.5f, Y);
    Check(brush.Begin(*doc, params, 26.5f, Y, state.PressureAt(26.5f, Y, Epoch + 1ms).value_or(1.0f)),
        "Mouse follows the production full-pressure fallback");
    brush.End();
    const auto alpha = [&](int x) { return doc->layers.Selected()->image->Pixels()[(9 * 40 + x) * 4 + 3]; };
    Check(alpha(9) == 63 && alpha(13) == 0, "Tablet adapter controls real brush opacity and diameter");
    Check(alpha(26) == 255 && alpha(30) == 255, "Mouse retains the nominal brush width and opacity");
}
}

int main() {
    try {
        TestClassesAndContact();
        TestFreshnessFocusAndHotplug();
        TestBrushRouting();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
