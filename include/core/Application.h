#pragma once

#include <filesystem>
#include <memory>

struct GLFWwindow;
namespace gui { class Workspace; }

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
    GLFWwindow* m_Window = nullptr;
    std::unique_ptr<gui::Workspace> m_Workspace;
    std::string m_IniPath;
    bool m_Glfw = false, m_ImGui = false, m_Platform = false, m_Renderer = false;
};

} // namespace core
