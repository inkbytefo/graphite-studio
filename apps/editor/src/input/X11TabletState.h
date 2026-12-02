#pragma once

#include <X11/Xlib.h>
#include <X11/extensions/XInput2.h>
#include <chrono>
#include <optional>
#include <unordered_map>

namespace gui::detail {

// Device decoding and contact lifetime for the live XInput2 adapter.
// Explicit timestamps make freshness deterministic without an X server.
class X11TabletState {
public:
    using Clock = std::chrono::steady_clock;

    void SetDevices(const XIDeviceInfo* devices, int count, Atom pressure, Atom alternate);
    bool Available() const { return !m_Axes.empty(); }
    void SetListening(bool enabled);
    void AdvanceFrame();
    void Read(const XIRawEvent& event, float x, float y, Clock::time_point now);
    std::optional<float> PressureAt(float x, float y, Clock::time_point now) const;

private:
    struct Axis {
        int number;
        double min, max;
        bool operator==(const Axis&) const = default;
    };
    struct Sample {
        float pressure;
        Clock::time_point at;
    };
    void Forget();

    std::unordered_map<int, Axis> m_Axes;
    std::optional<Sample> m_Hover, m_Contact;
    int m_HoverId = -1, m_ContactId = -1;
    float m_X = 0, m_Y = 0;
    bool m_Listening = false, m_ReleasePending = false;
};

} // namespace gui::detail
