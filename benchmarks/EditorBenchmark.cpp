#include "core/BrushEngine.h"
#include "core/Compositor.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <stdexcept>
#include <string_view>
#include <thread>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#else
#include <sys/resource.h>
#endif

namespace {
struct Scenario { std::string_view name; int width, height, layers, samples; bool dense; };
constexpr Scenario cases[]{
    {"smoke", 256, 144, 3, 5, true},
    {"4k8", 3840, 2160, 8, 7, false},
    {"4k-dense", 3840, 2160, 8, 7, true},
    {"8k-dense", 7680, 4320, 2, 7, true},
};
void Check(bool ok, const char* error) { if (!ok) throw std::runtime_error(error); }
double PeakMiB() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS counters{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)))
        return double(counters.PeakWorkingSetSize) / (1024 * 1024);
#else
    rusage stats{};
    if (getrusage(RUSAGE_SELF, &stats) == 0) {
#ifdef __APPLE__
        return double(stats.ru_maxrss) / (1024 * 1024);
#else
        return double(stats.ru_maxrss) / 1024;
#endif
    }
#endif
    return -1;
}
struct Context {
    GLFWwindow* window = nullptr;
    ~Context() { if (window) glfwDestroyWindow(window); glfwTerminate(); }
    bool Open() {
        for (bool nullPlatform : {false, true}) {
            glfwInitHint(GLFW_PLATFORM, nullPlatform ? GLFW_PLATFORM_NULL : GLFW_ANY_PLATFORM);
            if (!glfwInit()) continue;
            glfwDefaultWindowHints();
            glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
            glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
            glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 5);
            glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
            if (nullPlatform) glfwWindowHint(GLFW_CONTEXT_CREATION_API, GLFW_OSMESA_CONTEXT_API);
            window = glfwCreateWindow(32, 32, "Graphite benchmark context", nullptr, nullptr);
            if (window) break;
            glfwTerminate();
        }
        if (!window) return false;
        glfwMakeContextCurrent(window);
        return gladLoadGL(glfwGetProcAddress) && GLAD_GL_VERSION_4_5;
    }
};
std::unique_ptr<core::Document> Fixture(Scenario spec) {
    auto doc = core::Document::Create("A08 benchmark", spec.width, spec.height, {28, 36, 48, 255});
    Check(bool(doc), "Could not initialize benchmark document.");
    for (int i = 1; i < spec.layers; ++i) {
        core::LayerProperties props{"Paint " + std::to_string(i)};
        core::Bytes pixels(size_t(spec.width) * spec.height * 4);
        const int end = spec.dense ? spec.height : std::min(64, spec.height);
        const int columns = spec.dense ? spec.width : std::min(64, spec.width);
        for (int y = 0; y < end; ++y) {
            for (int x = 0; x < columns; ++x) {
                auto* dst = pixels.data() + (size_t(y) * spec.width + x) * 4;
                dst[0] = static_cast<unsigned char>((x + i * 17) & 255);
                dst[1] = static_cast<unsigned char>((y + i * 29) & 255);
                dst[2] = static_cast<unsigned char>((x + y + i * 43) & 255);
                dst[3] = 192;
            }
        }
        Check(doc->layers.Insert(doc->layers.Count(), std::move(props), std::move(pixels)) != nullptr, "Benchmark exceeds layer storage.");
    }
    doc->history.Commit(doc->layers, "Benchmark fixture");
    return doc;
}
template<class F> double Measure(F&& work) {
    const auto start = std::chrono::steady_clock::now();
    work();
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}
void Report(std::string_view name, std::vector<double> samples) {
    std::sort(samples.begin(), samples.end());
    const auto p95 = std::size_t(std::ceil(samples.size() * .95)) - 1;
    std::cout << name << "_median_ms=" << samples[samples.size() / 2] << '\n'
              << name << "_p95_ms=" << samples[p95] << '\n';
}
std::optional<GLint> AvailableVideoKiB(std::string_view renderer) {
    // Device-wide free dedicated memory; this is not the process's VRAM allocation.
    if (!GLAD_GL_NVX_gpu_memory_info || renderer.find("llvmpipe") != renderer.npos ||
        renderer.find("softpipe") != renderer.npos || renderer.find("Software") != renderer.npos) return {};
    GLint memory = 0;
    glGetIntegerv(GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX, &memory);
    return memory;
}
int Run(Scenario spec) {
    Context context;
    if (!context.Open()) { std::cerr << "OpenGL 4.5 Core is required.\n"; return 1; }
    const auto* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    const auto* renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    std::cout << "scenario=" << spec.name << '\n' << "resolution=" << spec.width << 'x' << spec.height
              << '\n' << "layers=" << spec.layers << '\n' << "samples=" << spec.samples
              << '\n' << "gl_version=" << (version ? version : "unknown")
              << '\n' << "renderer=" << (renderer ? renderer : "unknown") << '\n';
    auto doc = Fixture(spec);
    core::Compositor compositor;
    Check(compositor.Init(), "Could not initialize compositor.");
    const std::string_view rendererName = renderer ? renderer : "";
    const auto before = AvailableVideoKiB(rendererName);
    const auto initial = Measure([&] {
        Check(compositor.Render(doc->layers) != 0, "Initial composition failed.");
        glFinish();
    });
    std::cout << "first_render_ms=" << initial << '\n';
    core::BrushParams brush;
    brush.size = 48;
    brush.color = {0.92f, 0.32f, 0.19f, 0.75f};
    std::vector<double> strokes, frames, previews, asyncSubmit, asyncReady;
    std::optional<GLint> minFree = before;
    for (int i = 0; i < spec.samples; ++i) {
        const float x = spec.width * .32f + i * 7, y = spec.height * .44f + i * 4;
        core::BrushEngine painter;
        strokes.push_back(Measure([&] {
            Check(painter.Begin(*doc, brush, x, y), "Brush start failed.");
            for (int sample = 1; sample <= 6; ++sample) painter.Continue(x + 6 * sample, y + 2 * sample);
            painter.End();
        }));
        frames.push_back(Measure([&] {
            Check(compositor.Render(doc->layers) != 0, "Brush composition failed.");
            glFinish();
        }));
        core::CompositePreview reference;
        previews.push_back(Measure([&] {
            reference = compositor.ReadPreview(doc->layers, 256);
            Check(reference.width == 256 && reference.height > 0 && !reference.pixels.empty(), "Preview readback failed.");
        }));
        const auto beforeRead = std::chrono::steady_clock::now();
        asyncSubmit.push_back(Measure([&] {
            Check(compositor.BeginAsyncPreview(doc->layers, 256), "Could not start asynchronous preview.");
        }));
        const auto deadline = beforeRead + std::chrono::seconds(5);
        std::optional<core::CompositePreview> ready;
        do {
            ready = compositor.PollAsyncPreview();
            if (!ready && compositor.AsyncPreviewPending()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } while (!ready && compositor.AsyncPreviewPending() && std::chrono::steady_clock::now() < deadline);
        Check(ready && ready->width == reference.width && ready->height == reference.height &&
            ready->pixels == reference.pixels, "Asynchronous preview disagrees with synchronous pixels.");
        asyncReady.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - beforeRead).count());
        if (const auto available = AvailableVideoKiB(rendererName); available && minFree) minFree = std::min(*minFree, *available);
    }
    Report("brush_cpu", strokes);
    Report("brush_render_fenced", frames);
    Report("preview_256_readback", previews);
    Report("preview_256_async_submit", asyncSubmit);
    Report("preview_256_async_ready", asyncReady);
    const double rss = PeakMiB();
    if (rss >= 0) std::cout << "process_peak_rss_mib=" << rss << '\n';
    else std::cout << "process_peak_rss_mib=unavailable\n";
    if (before && minFree)
        std::cout << "device_free_vram_before_mib=" << *before / 1024.0 << "\ndevice_free_vram_min_sample_mib=" << *minFree / 1024.0 << '\n';
    else std::cout << "device_free_vram_mib=unavailable\n";
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    try {
        const std::string_view name = argc == 2 ? argv[1] : "smoke";
        for (const auto spec : cases) if (name == spec.name) return Run(spec);
        std::cerr << "Usage: graphite-benchmark [smoke|4k8|4k-dense|8k-dense]\n";
        return 2;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
