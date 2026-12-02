#pragma once
#include "core/Compositor.h"

struct GLFWwindow;

namespace agent {
class Graphics {
public:
    ~Graphics();
    core::Compositor& Get();
    void Invalidate() { if (m_Compositor) m_Compositor->Invalidate(); }
private:
    GLFWwindow* m_Window = nullptr;
    bool m_Initialized = false;
    std::unique_ptr<core::Compositor> m_Compositor;
};
}
