#include "Graphics.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <stdexcept>

namespace agent {
namespace {
GLFWwindow* OpenContext(bool headless) {
    glfwInitHint(GLFW_PLATFORM, headless ? GLFW_PLATFORM_NULL : GLFW_ANY_PLATFORM);
    if (!glfwInit()) return nullptr;
    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 5);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    if (headless) glfwWindowHint(GLFW_CONTEXT_CREATION_API, GLFW_OSMESA_CONTEXT_API);
    auto* window = glfwCreateWindow(32, 32, "Graphite render context", nullptr, nullptr);
    if (!window) glfwTerminate();
    return window;
}
}

Graphics::~Graphics() {
    m_Compositor.reset();
    if (m_Window) glfwDestroyWindow(m_Window);
    if (m_Initialized) glfwTerminate();
}

core::Compositor& Graphics::Get() {
    if (m_Compositor) return *m_Compositor;
    if (!m_Window) {
        m_Window = OpenContext(true);
        if (!m_Window) m_Window = OpenContext(false);
        if (!m_Window) throw std::runtime_error("Rendering requires OpenGL 4.5. Use a desktop session or install Mesa OSMesa.");
        m_Initialized = true;
        glfwMakeContextCurrent(m_Window);
    }
    if (!gladLoadGL(glfwGetProcAddress) || !GLAD_GL_VERSION_4_5)
        throw std::runtime_error("Could not load OpenGL 4.5.");
    auto compositor = std::make_unique<core::Compositor>();
    if (!compositor->Init()) throw std::runtime_error("Could not initialize the compositor.");
    m_Compositor = std::move(compositor);
    return *m_Compositor;
}
}
