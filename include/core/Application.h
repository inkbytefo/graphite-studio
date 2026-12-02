#pragma once

#include <filesystem>
#include <memory>

struct GLFWwindow;
namespace gui { class BrandAssets; class Workspace; }

namespace core {

class Application {
public:
    Application();
    ~Application();
    bool Init();
    void OpenAtStartup(const std::filesystem::path& path);
    bool EnableAgent(const std::filesystem::path& path);
    void Run();

private:
    void BeginFrame();
    void PresentFrame();
    void DrawStartup(double elapsed);
    bool PlayStartup();
    GLFWwindow* m_Window = nullptr;
    std::unique_ptr<gui::Workspace> m_Workspace;
    std::unique_ptr<gui::BrandAssets> m_Brand;
    double m_StartupBegan = 0;
    std::string m_IniPath;
    bool m_Glfw = false, m_ImGui = false, m_Platform = false, m_Renderer = false;
};

} // namespace core
