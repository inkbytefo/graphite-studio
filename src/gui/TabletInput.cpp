#include "gui/TabletInput.h"
#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#if !defined(_WIN32_WINNT) || _WIN32_WINNT < 0x0602
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0602
#endif
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#include <commctrl.h>
#elif defined(GRAPHITE_TABLET_X11)
#include <X11/Xlib.h>
#include <X11/extensions/XInput2.h>
#include <unordered_map>
#endif

namespace gui {
namespace {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
}

struct TabletInput::State {
    bool supported = false, available = false, contact = false;
    float x = 0, y = 0;
    std::optional<float> force;
    Clock::time_point sampled{};
    bool releasePending = false;

    void AdvanceFrame() {
        if (!releasePending) return;
        releasePending = false;
        contact = false;
        force.reset();
    }

#if defined(_WIN32)
    HWND window = nullptr;
    UINT32 contactDevice = 0;
    using ReadPen = BOOL (WINAPI*)(UINT32, POINTER_PEN_INFO*);
    ReadPen readPen = nullptr;
    static constexpr UINT_PTR SubclassId = 1;

    ~State() {
        if (window) RemoveWindowSubclass(window, WindowProc, SubclassId);
    }
    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM arg, LPARAM data, UINT_PTR, DWORD_PTR ref) {
        auto& state = *reinterpret_cast<State*>(ref);
        if (message == WM_NCDESTROY) {
            RemoveWindowSubclass(hwnd, WindowProc, SubclassId);
            state.window = nullptr;
        } else if (message == WM_KILLFOCUS || message == WM_POINTERCAPTURECHANGED) {
            state.releasePending = true;
        } else if (message == WM_POINTERUPDATE || message == WM_POINTERDOWN || message == WM_POINTERUP) {
            const UINT32 id = GET_POINTERID_WPARAM(arg);
            POINTER_PEN_INFO pen{};
            if (state.readPen(id, &pen) && (pen.penMask & PEN_MASK_PRESSURE)) {
                state.available = true;
                const auto flags = pen.pointerInfo.pointerFlags;
                const bool down = (flags & POINTER_FLAG_INCONTACT) && (flags & POINTER_FLAG_FIRSTBUTTON);
                if (down || (state.contact && state.contactDevice == id)) {
                    if (message == WM_POINTERDOWN || !state.contact) state.force.reset();
                    state.contact = true;
                    state.contactDevice = id;
                    POINT point = pen.pointerInfo.ptPixelLocation;
                    if (ScreenToClient(hwnd, &point)) {
                        state.x = static_cast<float>(point.x);
                        state.y = static_cast<float>(point.y);
                        state.sampled = Clock::now();
                        if (down) state.force = std::clamp(pen.pressure / 1024.0f, 0.0f, 1.0f);
                    }
                    state.releasePending = !down || (flags & POINTER_FLAG_CANCELED);
                }
            }
        }
        // Leave normal Windows pointer-to-mouse promotion and GLFW processing intact.
        return DefSubclassProc(hwnd, message, arg, data);
    }
#elif defined(GRAPHITE_TABLET_X11)
    struct Axis { int number; double min, max; };
    Display* display = nullptr;
    GLFWwindow* window = nullptr;
    int opcode = 0;
    bool listening = false;
    Atom pressure = 0, alternate = 0;
    std::unordered_map<int, Axis> axes;
    Clock::time_point refreshed{};
    int contactDevice = -1;
    int hoverDevice = -1;
    std::optional<float> hoverForce;
    Clock::time_point hoverSampled{};

    ~State() { if (display) XCloseDisplay(display); }

    void Refresh() {
        int count = 0;
        if (auto* devices = XIQueryDevice(display, XIAllDevices, &count)) {
            axes.clear();
            for (int i = 0; i < count; ++i) {
                const auto& device = devices[i];
                if (!device.enabled || (device.use != XISlavePointer && device.use != XIFloatingSlave)) continue;
                const XIValuatorClassInfo* axis = nullptr;
                bool touch = false;
                for (int j = 0; j < device.num_classes; ++j) {
                    const auto* kind = device.classes[j];
                    touch |= kind->type == XITouchClass;
                    if (kind->type != XIValuatorClass) continue;
                    const auto* value = reinterpret_cast<const XIValuatorClassInfo*>(kind);
                    if (value->label && (value->label == pressure || value->label == alternate) &&
                        value->mode == XIModeAbsolute && value->max > value->min)
                        axis = value;
                }
                if (!touch && axis)
                    axes.emplace(device.deviceid, Axis{axis->number, axis->min, axis->max});
            }
            XIFreeDeviceInfo(devices);
            if (!axes.contains(contactDevice)) { contact = false; force.reset(); }
            available = !axes.empty();
        }
        refreshed = Clock::now();
    }

    void Listen(bool enable) {
        if (listening == enable) return;
        unsigned char mask[XIMaskLen(XI_LASTEVENT)]{};
        if (enable) {
            // Raw root notifications are passive. Selecting XI_ButtonPress on the app
            // window would claim pointer input and starve GLFW of ordinary mouse clicks.
            XISetMask(mask, XI_RawMotion);
            XISetMask(mask, XI_RawButtonPress);
            XISetMask(mask, XI_RawButtonRelease);
        }
        XIEventMask events{XIAllDevices, sizeof(mask), mask};
        if (XISelectEvents(display, DefaultRootWindow(display), &events, 1) != Success) {
            supported = available = false;
            return;
        }
        XSync(display, False);
        listening = enable;
        force.reset(); hoverForce.reset();
        contact = releasePending = false;
    }

    void Read(const XIRawEvent& event, float cursorX, float cursorY) {
        const bool pressed = event.evtype == XI_RawButtonPress && event.detail == 1;
        const bool released = event.evtype == XI_RawButtonRelease && event.detail == 1;
        if (event.evtype != XI_RawMotion && !pressed && !released) return;
        auto found = axes.find(event.deviceid);
        if (found == axes.end()) found = axes.find(event.sourceid);
        if (found == axes.end()) return;
        const int id = found->first;
        const auto now = Clock::now();
        if (hoverDevice != id) {
            hoverDevice = id;
            hoverForce.reset();
        }
        const auto& axis = found->second;
        if (axis.number >= 0 && axis.number / 8 < event.valuators.mask_len &&
            XIMaskIsSet(event.valuators.mask, axis.number)) {
            int offset = 0;
            for (int index = 0; index < axis.number; ++index)
                if (XIMaskIsSet(event.valuators.mask, index)) ++offset;
            const auto value = (event.valuators.values[offset] - axis.min) / (axis.max - axis.min);
            if (std::isfinite(value) && !released) {
                hoverForce = static_cast<float>(std::clamp(value, 0.0, 1.0));
                hoverSampled = now;
            }
        }
        if (!contact || contactDevice != id) {
            if (!pressed) return;
            contactDevice = id;
            force.reset();
            contact = true;
        }
        if (pressed) releasePending = false;
        if (releasePending && !released) return;
        x = cursorX;
        y = cursorY;
        sampled = now;
        if (hoverForce && now - hoverSampled <= 250ms && !released) force = hoverForce;
        // Keep a quick tap available to the matching GLFW frame, not to subsequent mouse input.
        releasePending |= released;
    }
#endif
};

TabletInput::TabletInput() : m_State(std::make_unique<State>()) {}
TabletInput::~TabletInput() = default;

void TabletInput::Init(GLFWwindow* window) {
#if defined(_WIN32)
    auto& state = *m_State;
    state.window = glfwGetWin32Window(window);
    if (const auto user = GetModuleHandleW(L"user32.dll"))
        state.readPen = std::bit_cast<State::ReadPen>(GetProcAddress(user, "GetPointerPenInfo"));
    state.supported = state.window && state.readPen &&
        SetWindowSubclass(state.window, State::WindowProc, State::SubclassId, reinterpret_cast<DWORD_PTR>(&state));
    if (!state.supported) state.window = nullptr;
#elif defined(GRAPHITE_TABLET_X11)
    if (glfwGetPlatform() == GLFW_PLATFORM_X11) {
        auto& state = *m_State;
        state.display = XOpenDisplay(nullptr);
        if (!state.display) return;
        int eventBase = 0, errorBase = 0, major = 2, minor = 2;
        if (!XQueryExtension(state.display, "XInputExtension", &state.opcode, &eventBase, &errorBase) ||
            XIQueryVersion(state.display, &major, &minor) != Success) return;
        state.window = window;
        state.pressure = XInternAtom(state.display, "Abs Pressure", False);
        state.alternate = XInternAtom(state.display, "Pressure", False);
        state.supported = true;
        state.Refresh();
        return;
    }
#endif
    (void)window;
}

void TabletInput::BeginFrame() {
#if defined(_WIN32)
    m_State->AdvanceFrame();
#endif
}

void TabletInput::Poll() {
#if defined(GRAPHITE_TABLET_X11)
    auto& state = *m_State;
    if (!state.supported) return;
    state.AdvanceFrame();
    if (Clock::now() - state.refreshed >= 2s) state.Refresh();
    state.Listen(state.available && glfwGetWindowAttrib(state.window, GLFW_FOCUSED));
    double x = 0, y = 0;
    if (state.listening) glfwGetCursorPos(state.window, &x, &y);
    for (int i = 0; i < 512 && XPending(state.display); ++i) {
        XEvent event;
        XNextEvent(state.display, &event);
        if (event.type != GenericEvent || event.xcookie.extension != state.opcode ||
            !XGetEventData(state.display, &event.xcookie))
            continue;
        if (state.listening && (event.xcookie.evtype == XI_RawMotion || event.xcookie.evtype == XI_RawButtonPress ||
            event.xcookie.evtype == XI_RawButtonRelease))
            state.Read(*static_cast<const XIRawEvent*>(event.xcookie.data), static_cast<float>(x), static_cast<float>(y));
        XFreeEventData(state.display, &event.xcookie);
    }
#endif
}

std::optional<float> TabletInput::PressureAt(float clientX, float clientY) const {
    const auto& state = *m_State;
    if (!state.contact || std::hypot(clientX - state.x, clientY - state.y) > 6.0f ||
        Clock::now() - state.sampled > 250ms)
        return std::nullopt;
    return state.force;
}

const char* TabletInput::Description() const {
    if (!m_State->supported) return "Pen pressure unavailable on this platform; mouse works normally.";
#if defined(_WIN32)
    if (!m_State->available) return "No pressure sample received. Touch the canvas with a pen to verify.";
    return "Windows Ink pen pressure received.";
#else
    if (!m_State->available) return "No pressure-capable pen detected; mouse works normally.";
    return "Pressure-capable X11 pen detected.";
#endif
}

} // namespace gui
