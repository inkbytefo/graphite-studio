#pragma once
#include "render2d/Compositor.h"
#include "gfx/Device.h"

struct GLFWwindow;

namespace agent {
class Graphics {
public:
    ~Graphics();
    render2d::Compositor& Get();
    void Invalidate() { if (m_Compositor) m_Compositor->Invalidate(); }
private:
    gfx::Device m_Device;
    GLFWwindow* m_Window = nullptr;
    bool m_Initialized = false;
    std::unique_ptr<render2d::Compositor> m_Compositor;
};
}
