# Build and test Graphite Studio

Use CMake 3.21 or later, a C/C++ toolchain with C++20 support, and Git. Test targets require Python 3; CI uses Python 3.12. Full editor and agent configurations fetch pinned dependencies at configure time and compile and embed their graphics shaders at build time.

## Offline document library

Install Ninja and run:

```sh
cmake --preset document-only
cmake --build --preset document-only
ctest --preset document-only
```

This preset needs no downloads and builds neither BGFX, GLFW, ImGui, the editor, nor the agent. It builds the document library and runs CPU-only tests.

## Linux desktop and agent

These commands follow the Ubuntu 24.04 CI setup. The ATK, AT-SPI, D-Bus, and GI packages are for the optional accessibility bridge and its smoke test.

```sh
sudo apt-get update
sudo apt-get install -y build-essential cmake git ninja-build python3-venv \
  libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev \
  libgl-dev libglx-dev libgl1-mesa-dri mesa-vulkan-drivers mesa-utils xvfb xauth \
  libatk-bridge2.0-dev at-spi2-core gir1.2-atspi-2.0 python3-gi dbus-daemon xdotool
python3 -m venv .venv
. .venv/bin/activate
python -m pip install --requirement ci/requirements.txt
bash ci/linux.sh build build/linux
bash ci/linux.sh test build/linux
```

The full desktop or agent build needs CMake 3.24+ for the pinned Blend2D rasterizer. The offline document preset retains the project’s original CMake minimum.

Launch `./build/linux/GraphiteStudio`, optionally followed by one or more project or image paths. The agent executable is `./build/linux/graphite-agent`; run it without arguments for its JSONL and MCP invocation modes. Both applications select X11 on Linux; native Wayland is not implemented. The strict Linux gate uses software OpenGL and Vulkan and launches Xvfb if no display is supplied. It rejects missing and skipped tests. A passing software run does not validate hardware performance or physical stylus behavior.

To test the native AT-SPI accessibility bridge:

```sh
xvfb-run -a -s '-screen 0 1440x920x24 +extension GLX' \
  dbus-run-session -- bash ci/linux-atspi.sh "$PWD/build/linux"
```

The AT-SPI script uses the distribution Python by default. Additional native editor smoke scripts in [apps/editor/tests](../apps/editor/tests/) cover vector Pen/node tools, paint drafts, canvas navigation, Brush Studio, tab lifecycle, and the single workspace. The strict gate runs the mixed raster/vector seal workflow on OpenGL and Vulkan. To create the desktop fixture, run `VectorWorkflow.py` with `GRAPHITE_VECTOR_EVIDENCE` set to an output directory. They are not CTest entries; see each script for its dependencies and arguments.

## Windows desktop and agent

Install Visual Studio 2022 or Build Tools with **Desktop development with C++**, including MSVC x64 and a Windows SDK, plus CMake, Git, and Python. In PowerShell:

```powershell
python -m pip install --requirement ci/requirements.txt
$pythonPath = (Get-Command python).Source
cmake -S . -B build/windows -G "Visual Studio 17 2022" -A x64 -DBUILD_TESTING=ON -DGRAPHITE_BUILD_AGENT=ON "-DPython_EXECUTABLE=$pythonPath" "-DPython3_EXECUTABLE=$pythonPath"
cmake --build build/windows --config Release --parallel 2
ctest --test-dir build/windows -C Release --output-on-failure --no-tests=error
.\build\windows\Release\GraphiteStudio.exe
```

The agent is `build/windows/Release/graphite-agent.exe`. Windows CI builds Release and runs portable tests; it does not automatically exercise the Direct3D 12/Vulkan/OpenGL driver matrix or a physical pen. For native verification, open a project with layers and masks, paint and undo, save and reopen, then export. Repeat under each backend and compare outputs. Record the exact commit, OS, GPU, driver, and backend. Use a compatible physical tablet to check pressure and that hover does not paint.

## Backend selection and build options

| Target | Automatic backend candidate order |
| --- | --- |
| Linux (X11) | Vulkan, OpenGL |
| Windows | Direct3D 12, Vulkan, OpenGL |
| macOS | Metal |

This is the candidate list in source, not a runtime certification. OpenGL shaders target GLSL 430. The repository has Linux and Windows CI jobs but no macOS job, so verify Metal on a macOS host. **Workspace → Graphics settings…** saves the desktop preference for the next launch. The process environment variable `GRAPHITE_BACKEND` accepts `auto`, `vulkan`, `opengl`, `d3d12`, or `metal`. A specifically overridden backend must initialize or the application fails instead of falling back.

| CMake option | Default | Purpose |
| --- | --- | --- |
| `GRAPHITE_BUILD_DESKTOP` | ON | Build the desktop editor. |
| `GRAPHITE_BUILD_AGENT` | ON | Build the agent executable. The live bridge is enabled when both editor and agent are built. |
| `GRAPHITE_BUILD_BENCHMARKS` | OFF | Build `graphite-benchmark`; modes: `smoke`, `4k8`, `4k-dense`, `8k-dense`. |
| `GRAPHITE_ENABLE_ATSPI` | ON | Build the Linux accessibility bridge if ATK and ATK bridge development libraries are found. |
| `GRAPHITE_REQUIRE_BGFX_TESTS` | OFF | Require BGFX to initialize for the registered strict tests; on in the Linux CI build. |
| `GRAPHITE_BGFX_HOST_SHADERC` | Unset | Path to a runnable host shader compiler built from the pinned BGFX sources; otherwise the build supplies its own. |
| `BUILD_TESTING` | ON | Build and register CTest targets. |

Use separate build directories for different target combinations. For the authoritative configuration, see the [CI workflow](../.github/workflows/ci.yml), [test registrations](../tests/CMakeLists.txt), [backend implementation](../modules/graphics/src/Device.cpp), and [shader build rules](../modules/graphics/CMakeLists.txt).
