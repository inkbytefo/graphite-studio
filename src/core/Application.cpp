#include "core/Application.h"
#include "core/Document.h"
#include "gui/Theme.h"
#include "gui/Workspace.h"
#include <glad/gl.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include <cstdlib>
#include <iostream>

namespace core {
namespace {

constexpr double SplashSeconds = 1.35;

std::filesystem::path SettingsDirectory() {
#ifdef _WIN32
    if (const auto* path = _wgetenv(L"APPDATA")) return std::filesystem::path(path) / "Graphite Studio";
#else
    if (const auto* path = std::getenv("XDG_CONFIG_HOME"); path && *path)
        return std::filesystem::path(path) / "graphite-studio";
    if (const auto* path = std::getenv("HOME"); path && *path)
        return std::filesystem::path(path) / ".config" / "graphite-studio";
#endif
    return {};
}

void Drop(GLFWwindow* window, int count, const char** paths) {
    auto* workspace = static_cast<gui::Workspace*>(glfwGetWindowUserPointer(window));
    for (int i = 0; workspace && i < count; ++i) workspace->QueueOpen(PathFromText(paths[i]));
}

} // namespace

Application::Application() = default;

Application::~Application() {
    if (m_Window) glfwMakeContextCurrent(m_Window);
    m_Startup.reset();
    m_Workspace.reset();
    if (m_Renderer) ImGui_ImplOpenGL3_Shutdown();
    if (m_Platform) ImGui_ImplGlfw_Shutdown();
    if (m_ImGui) ImGui::DestroyContext();
    if (m_Window) glfwDestroyWindow(m_Window);
    if (m_Glfw) glfwTerminate();
}

bool Application::Init() {
    glfwSetErrorCallback([](int, const char* error) { std::cerr << error << '\n'; });
    if (!(m_Glfw = glfwInit())) return false;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 5);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    m_Window = glfwCreateWindow(1440, 900, "Graphite Studio", nullptr, nullptr);
    if (!m_Window) {
        std::cerr << "Graphite Studio requires an OpenGL 4.5 core context.\n";
        return false;
    }
    const auto platform = glfwGetPlatform();
    if (platform == GLFW_PLATFORM_X11 || platform == GLFW_PLATFORM_WIN32) {
        auto image = gui::BrandAssets::AppMark();
        if (image.IsLoaded()) {
            const GLFWimage icon{image.GetWidth(), image.GetHeight(), image.GetPixels()};
            glfwSetWindowIcon(m_Window, 1, &icon);
        }
    }
    glfwSetWindowSizeLimits(m_Window, 850, 550, GLFW_DONT_CARE, GLFW_DONT_CARE);
    glfwMakeContextCurrent(m_Window);
    glfwSwapInterval(1);
    if (!gladLoadGL(glfwGetProcAddress) || !GLAD_GL_VERSION_4_5) return false;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    m_ImGui = true;
    auto& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_DockingEnable;
    io.ConfigDockingWithShift = false;
    io.IniFilename = nullptr;
    const auto dir = SettingsDirectory();
    if (!dir.empty()) {
        std::error_code error;
        std::filesystem::create_directories(dir, error);
        if (!error) {
            m_IniPath = PathText(dir / "workspace-v1.ini");
            io.IniFilename = m_IniPath.c_str();
        }
    }
    gui::ApplyGraphiteTheme();
    gui::InitFonts(io);
    if (!(m_Platform = ImGui_ImplGlfw_InitForOpenGL(m_Window, true))) return false;
    if (!(m_Renderer = ImGui_ImplOpenGL3_Init("#version 450"))) return false;

    m_Startup = std::make_unique<gui::StartupScreen>();
    if (!m_Startup->Init()) m_Startup.reset();
    glfwShowWindow(m_Window);
    if (m_Startup) {
        glfwPollEvents();
        m_StartupBegan = glfwGetTime();
        DrawStartup();
    }

    m_Workspace = std::make_unique<gui::Workspace>();
    if (!m_Workspace->Init()) return false;
    if (!dir.empty()) m_Workspace->EnableRecovery(dir / "recovery");
    glfwSetWindowUserPointer(m_Window, m_Workspace.get());
    glfwSetDropCallback(m_Window, Drop);
    return true;
}

void Application::OpenAtStartup(const std::filesystem::path& path) {
    m_Workspace->QueueOpen(path);
}

bool Application::EnableAgent(const std::filesystem::path& path) {
#ifdef GRAPHITE_LIVE_AGENT
    try {
        m_Workspace->EnableAgent(path);
        return true;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
    }
#else
    (void)path;
    std::cerr << "Live agent support is disabled in this build.\n";
#endif
    return false;
}

void Application::BeginFrame() {
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
}

void Application::PresentFrame() {
    ImGui::Render();
    int width = 0, height = 0;
    glfwGetFramebufferSize(m_Window, &width, &height);
    glViewport(0, 0, width, height);
    glClearColor(0.08f, 0.079f, 0.074f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    glfwSwapBuffers(m_Window);
}

void Application::DrawStartup() {
    BeginFrame();
    m_Startup->Render(static_cast<float>((glfwGetTime() - m_StartupBegan) / SplashSeconds));
    PresentFrame();
}

void Application::Run() {
    while (m_Startup && glfwGetTime() - m_StartupBegan < SplashSeconds) {
        glfwPollEvents();
        if (glfwWindowShouldClose(m_Window)) return;
        if (glfwGetKey(m_Window, GLFW_KEY_ESCAPE) == GLFW_PRESS) break;
        DrawStartup();
        glfwWaitEventsTimeout(1.0 / 60.0);
    }
    m_Startup.reset();

    while (!m_Workspace->WantsQuit()) {
        glfwPollEvents();
        if (glfwWindowShouldClose(m_Window)) {
            glfwSetWindowShouldClose(m_Window, GLFW_FALSE);
            m_Workspace->RequestQuit();
        }
        if (glfwGetWindowAttrib(m_Window, GLFW_ICONIFIED)) {
            glfwWaitEventsTimeout(0.08);
        }
        BeginFrame();
        m_Workspace->Tick();
        if (!m_Workspace->WantsQuit()) m_Workspace->Render(m_Window);
        PresentFrame();
    }
}

} // namespace core
