#pragma once

#include <bgfx/bgfx.h>
#include <cstdint>
#include <string_view>

struct GLFWwindow;
namespace gfx {
enum class Backend { Auto, Vulkan, OpenGL, Direct3D12, Metal };
Backend RequestedBackend();
std::string_view ActiveBackend();

class Device {
public:
    Device() = default;
    ~Device();
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;
    bool Open(GLFWwindow* window, Backend request);
    void Shutdown();
private:
    bool m_Opened = false;
};

bool Ready();
bgfx::ViewId NextView();
bgfx::ViewId PresentView();
std::uint32_t Frame();
std::uint32_t LastFrame();
void Drain(std::uint32_t target);
void Resize(int width, int height);
bgfx::ProgramHandle Program(std::string_view name);
bgfx::VertexBufferHandle CreateFullscreenTriangle();
} // namespace gfx
