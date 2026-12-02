#include "X11TabletState.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace gui::detail {
namespace {
constexpr auto MaxAge = std::chrono::milliseconds(250);
constexpr float CursorTolerance = 6.0f;
}

void X11TabletState::SetDevices(const XIDeviceInfo* devices, int count, Atom pressure, Atom alternate) {
    std::unordered_map<int, Axis> axes;
    for (int i = 0; devices && i < count; ++i) {
        const auto& device = devices[i];
        if (!device.enabled || (device.use != XISlavePointer && device.use != XIFloatingSlave)) continue;
        std::optional<Axis> axis;
        bool touch = false;
        for (int j = 0; j < device.num_classes; ++j) {
            const auto* kind = device.classes[j];
            if (!kind) continue;
            touch |= kind->type == XITouchClass;
            if (kind->type != XIValuatorClass) continue;
            const auto& value = *reinterpret_cast<const XIValuatorClassInfo*>(kind);
            if (value.number >= 0 && value.label && (value.label == pressure || value.label == alternate) &&
                value.mode == XIModeAbsolute && std::isfinite(value.min) && std::isfinite(value.max) &&
                value.max > value.min && std::isfinite(value.max - value.min))
                axis = Axis{value.number, value.min, value.max};
        }
        if (!touch && axis) axes.emplace(device.deviceid, *axis);
    }
    const auto changed = [&](int id) {
        if (id < 0) return false;
        const auto previous = m_Axes.find(id), current = axes.find(id);
        return current == axes.end() || previous == m_Axes.end() || current->second != previous->second;
    };
    if (changed(m_ContactId) || changed(m_HoverId)) Forget();
    m_Axes = std::move(axes);
}

void X11TabletState::SetListening(bool enabled) {
    if (m_Listening == enabled) return;
    m_Listening = enabled;
    Forget();
}

void X11TabletState::Forget() {
    m_Hover.reset();
    m_Contact.reset();
    m_HoverId = m_ContactId = -1;
    m_ReleasePending = false;
}

void X11TabletState::AdvanceFrame() {
    if (m_ReleasePending) Forget();
}

void X11TabletState::Read(const XIRawEvent& event, float x, float y, Clock::time_point now) {
    if (!m_Listening || !std::isfinite(x) || !std::isfinite(y)) return;
    const bool pressed = event.evtype == XI_RawButtonPress && event.detail == 1;
    const bool released = event.evtype == XI_RawButtonRelease && event.detail == 1;
    if (event.evtype != XI_RawMotion && !pressed && !released) return;
    // XI2 can supply master and slave copies. A nonzero source identifies the physical
    // device; old/slave-only packets can identify it by deviceid instead.
    const auto found = m_Axes.find(event.sourceid > 0 ? event.sourceid : event.deviceid);
    if (found == m_Axes.end()) {
        if (pressed && event.sourceid > 0) Forget();
        return;
    }
    const int id = found->first;
    if (m_HoverId != id) {
        m_HoverId = id;
        m_Hover.reset();
    }
    const auto& axis = found->second;
    const auto& valuators = event.valuators;
    if (!released && valuators.mask && valuators.values && axis.number / 8 < valuators.mask_len &&
        XIMaskIsSet(valuators.mask, axis.number)) {
        int offset = 0;
        for (int index = 0; index < axis.number; ++index)
            if (XIMaskIsSet(valuators.mask, index)) ++offset;
        const auto value = (valuators.values[offset] - axis.min) / (axis.max - axis.min);
        if (std::isfinite(value))
            m_Hover = Sample{static_cast<float>(std::clamp(value, 0.0, 1.0)), now};
    }
    if (m_ContactId != id) {
        if (!pressed) return;
        m_ContactId = id;
        m_Contact.reset();
    }
    if (pressed) m_ReleasePending = false;
    if (m_ReleasePending && !released) return;
    m_X = x;
    m_Y = y;
    if (m_Hover && now - m_Hover->at <= MaxAge && !released) m_Contact = m_Hover;
    // A release may share a GLFW frame with a quick tap. Never re-use it next frame.
    m_ReleasePending |= released;
}

std::optional<float> X11TabletState::PressureAt(float x, float y, Clock::time_point now) const {
    if (!m_Listening || !m_Contact || now < m_Contact->at || now - m_Contact->at > MaxAge ||
        !std::isfinite(x) || !std::isfinite(y) || std::hypot(x - m_X, y - m_Y) > CursorTolerance)
        return std::nullopt;
    return m_Contact->pressure;
}

} // namespace gui::detail
