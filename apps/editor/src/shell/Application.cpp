#include "gui/Application.h"
#include "core/Document.h"
#include "gui/Theme.h"
#include "gui/NativeAccessibility.h"
#include "gui/BrandAssets.h"
#include "gui/StartupScreen.h"
#include "gui/Workspace.h"
#include "gfx/Device.h"
#include "gfx/ImGuiRenderer.h"
#include "gfx/Preferences.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "imgui_impl_glfw.h"
#include <cstdlib>
#include <iostream>

namespace core {
namespace {

constexpr double SplashSeconds = 1.35;
constexpr double FadeOutSeconds = .09;
constexpr double FadeInSeconds = .13;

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
    gui::ShutdownNativeAccessibility();
    m_Workspace.reset();
    m_Brand.reset();
    m_Renderer.reset();
    if (m_Platform) ImGui_ImplGlfw_Shutdown();
    if (m_ImGui) ImGui::DestroyContext();
    m_Device.reset();
    if (m_Window) glfwDestroyWindow(m_Window);
    if (m_Glfw) glfwTerminate();
}

bool Application::Init() {
    glfwSetErrorCallback([](int, const char* error) { std::cerr << error << '\n'; });
#if defined(__linux__)
    glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
#endif
    if (!(m_Glfw = glfwInit())) return false;
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    m_Window = glfwCreateWindow(1440, 900, "Graphite Studio", nullptr, nullptr);
    if (!m_Window) {
        std::cerr << "Graphite Studio could not create a native window.\n";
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
    const auto dir = SettingsDirectory();
    const auto graphicsFile = dir.empty() ? std::filesystem::path{} : dir / "graphics-v1.txt";
    const auto preferred = gfx::ReadPreference(graphicsFile);
    const bool overridden = std::getenv("GRAPHITE_BACKEND") != nullptr;
    bool recovered = false;
    m_Device = std::make_unique<gfx::Device>();
    try {
        const auto requested = overridden ? gfx::RequestedBackend() : preferred;
        if (!m_Device->Open(m_Window, requested)) {
            recovered = !overridden && requested != gfx::Backend::Auto && m_Device->Open(m_Window, gfx::Backend::Auto);
            if (!recovered) {
                std::cerr << "Could not initialize the requested BGFX backend.\n";
                return false;
            }
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return false;
    }
    std::cout << "BGFX backend: " << gfx::ActiveBackend() << '\n';
    glfwGetFramebufferSize(m_Window, &m_Width, &m_Height);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    m_ImGui = true;
    auto& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_DockingEnable;
    io.ConfigDockingWithShift = false;
    io.ConfigDpiScaleFonts = true;
    io.IniFilename = nullptr;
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
    if (!(m_Platform = ImGui_ImplGlfw_InitForOther(m_Window, true))) return false;
    m_Renderer = std::make_unique<gfx::ImGuiRenderer>();
    if (!m_Renderer->Init()) return false;

    m_Brand = std::make_unique<gui::BrandAssets>();
    if (!m_Brand->Init()) {
        std::cerr << "Could not initialize embedded brand assets.\n";
        return false;
    }

    gui::InitializeNativeAccessibility();
    glfwShowWindow(m_Window);
    glfwPollEvents();
    m_StartupBegan = glfwGetTime();
    DrawStartup(0.0);

    m_Workspace = std::make_unique<gui::Workspace>(*m_Brand);
    if (!m_Workspace->Init(m_Window)) return false;
    m_Workspace->SetGraphicsPreferences(graphicsFile, preferred, recovered, overridden);
    if (!dir.empty()) {
        m_Workspace->EnableRecovery(dir / "recovery");
        m_Workspace->LoadRecentProjects(dir / "recent-projects");
        m_Workspace->LoadAccessibility(dir / "accessibility-v1.txt");
        m_Workspace->SetBrushDirectory(dir / "brushes-v1");
    }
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
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    if (!gui::NativeAccessibilityAvailable()) return;
    int x = 0, y = 0, width = 0, height = 0;
    if (glfwGetPlatform() != GLFW_PLATFORM_WAYLAND) glfwGetWindowPos(m_Window, &x, &y);
    glfwGetWindowSize(m_Window, &width, &height);
    gui::BeginNativeAccessibilityFrame(x, y, width, height,
        glfwGetWindowAttrib(m_Window, GLFW_FOCUSED) == GLFW_TRUE);
}

void Application::PresentFrame() {
    gui::EndNativeAccessibilityFrame();
    ImGui::Render();
    int width = 0, height = 0;
    glfwGetFramebufferSize(m_Window, &width, &height);
    if (width > 0 && height > 0) {
        if (width != m_Width || height != m_Height) {
            gfx::Resize(width, height);
            m_Width = width; m_Height = height;
        }
        m_Renderer->Draw(*ImGui::GetDrawData(), width, height);
    }
    gfx::Frame();
}

void Application::DrawStartup(double elapsed) {
    BeginFrame();
    gui::DrawStartupScreen(*m_Brand, static_cast<float>(elapsed / SplashSeconds));
    if (elapsed > SplashSeconds)
        gui::DrawStartupShade(static_cast<float>((elapsed - SplashSeconds) / FadeOutSeconds));
    PresentFrame();
}

bool Application::PlayStartup() {
    while (!glfwWindowShouldClose(m_Window)) {
        const double elapsed = glfwGetTime() - m_StartupBegan;
        if (elapsed >= SplashSeconds + FadeOutSeconds) return true;
        if (glfwGetKey(m_Window, GLFW_KEY_ESCAPE) == GLFW_PRESS) return false;
        DrawStartup(elapsed);
        glfwWaitEventsTimeout(1.0 / 60.0);
    }
    return false;
}

void Application::Run() {
    bool revealing = PlayStartup();
    if (glfwWindowShouldClose(m_Window)) return;
    double fadeStart = -1.0;
    while (!m_Workspace->WantsQuit()) {
        m_Workspace->BeginPointerFrame();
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
        if (revealing) {
            const double now = glfwGetTime();
            if (fadeStart < 0.0) fadeStart = now;
            const double elapsed = now - fadeStart;
            if (elapsed < FadeInSeconds)
                gui::DrawStartupShade(static_cast<float>(1.0 - elapsed / FadeInSeconds));
            else revealing = false;
        }
        PresentFrame();
    }
}

} // namespace core
