#pragma once

#include <memory>
#include <optional>

struct GLFWwindow;

namespace gui {

// Supplies pressure only for a positively identified native pen in contact.
// GLFW continues to own pointer position, buttons and all mouse interaction.
class TabletInput {
public:
    TabletInput();
    ~TabletInput();
    TabletInput(const TabletInput&) = delete;
    TabletInput& operator=(const TabletInput&) = delete;

    void Init(GLFWwindow* window);
    void BeginFrame();
    void Poll();
    std::optional<float> PressureAt(float clientX, float clientY) const;
    const char* Description() const;

private:
    struct State;
    std::unique_ptr<State> m_State;
};

} // namespace gui
