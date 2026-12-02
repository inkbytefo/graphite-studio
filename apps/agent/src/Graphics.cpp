#include "Graphics.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <stdexcept>

namespace agent {
Graphics::~Graphics() {
    m_Compositor.reset();
    m_Device.Shutdown();
    if (m_Window) glfwDestroyWindow(m_Window);
    if (m_Initialized) glfwTerminate();
}

render2d::Compositor& Graphics::Get() {
    if (m_Compositor) return *m_Compositor;
    if (!gfx::Ready()) {
        const auto request = gfx::RequestedBackend();
        if (!m_Device.Open(nullptr, request)) {
#if defined(__linux__)
            glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
#endif
            m_Initialized = glfwInit();
            if (m_Initialized) {
                glfwDefaultWindowHints();
                glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
                glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
                m_Window = glfwCreateWindow(32, 32, "Graphite BGFX agent", nullptr, nullptr);
            }
            if (!m_Window || !m_Device.Open(m_Window, request))
                throw std::runtime_error("Could not initialize a BGFX device for the agent.");
        }
    }
    auto compositor = std::make_unique<render2d::Compositor>();
    if (!compositor->Init()) throw std::runtime_error("Could not initialize the BGFX compositor.");
    m_Compositor = std::move(compositor);
    return *m_Compositor;
}
}
