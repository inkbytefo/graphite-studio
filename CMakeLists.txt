cmake_minimum_required(VERSION 3.21)
project(GraphiteStudio LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/utf-8>")
endif()

include(FetchContent)
include(CTest)
find_package(Threads REQUIRED)

set(GLFW_BUILD_DOCS OFF CACHE BOOL "")
set(GLFW_BUILD_TESTS OFF CACHE BOOL "")
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "")
set(GLFW_INSTALL OFF CACHE BOOL "")
FetchContent_Declare(glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.4
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(glfw)
include(cmake/GraphiteGraphics.cmake)

FetchContent_Declare(imgui_source
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.92.7-docking
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(imgui_source)

add_library(graphite_imgui STATIC
    ${imgui_source_SOURCE_DIR}/imgui.cpp
    ${imgui_source_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_source_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_source_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_source_SOURCE_DIR}/backends/imgui_impl_glfw.cpp)
target_include_directories(graphite_imgui PUBLIC
    ${imgui_source_SOURCE_DIR} ${imgui_source_SOURCE_DIR}/backends)
target_link_libraries(graphite_imgui PUBLIC glfw)
target_compile_definitions(graphite_imgui PRIVATE GLFW_INCLUDE_NONE)

add_library(graphite_core STATIC
    src/core/StagedFile.cpp
    src/core/RecoveryWrite.cpp
    src/core/Image.cpp
    src/core/Layer.cpp
    src/core/LayerStack.cpp
    src/core/LayerTopology.cpp
    src/core/GroupOperations.cpp
    src/core/Compositor.cpp
    src/core/CompositePass.cpp
    src/core/GraphicsPreferences.cpp
    src/core/HistoryManager.cpp
    src/core/DocumentCommands.cpp
    src/core/Selection.cpp
    src/core/BrushEngine.cpp
    src/core/Document.cpp
    src/platform/FileDialogs.cpp)
target_include_directories(graphite_core PUBLIC include PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(graphite_core PUBLIC graphite_gfx PRIVATE Threads::Threads)
if(WIN32)
    target_link_libraries(graphite_core PRIVATE comdlg32)
endif()

set(brand_header "${CMAKE_CURRENT_BINARY_DIR}/GraphiteBrandData.h")
add_custom_command(
    OUTPUT "${brand_header}"
    COMMAND "${CMAKE_COMMAND}" "-DASSETS=${CMAKE_CURRENT_SOURCE_DIR}/resources"
        "-DOUTPUT=${brand_header}" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedBrandAssets.cmake"
    DEPENDS resources/icons-atlas.png resources/graphite_logo.png resources/logo2.png
        resources/startup-study.jpg cmake/EmbedBrandAssets.cmake
    VERBATIM)

add_executable(GraphiteStudio
    "${brand_header}"
    src/main.cpp
    src/core/Application.cpp
    src/gfx/ImGuiRenderer.cpp
    src/gui/CanvasView.cpp
    src/gui/TabletInput.cpp
    src/gui/Theme.cpp
    src/gui/Accessibility.cpp
    src/gui/AccessibilityPanel.cpp
    src/gui/GraphicsSettings.cpp
    src/gui/BrandAssets.cpp
    src/gui/StartupScreen.cpp
    src/gui/WelcomeScreen.cpp
    src/gui/RecentProjects.cpp
    src/gui/DocumentPresets.cpp
    src/gui/Workspace.cpp
    src/gui/Toolbar.cpp
    src/gui/EditorPanels.cpp
    src/gui/ToneControls.cpp
    src/gui/EditorDialogs.cpp
    src/gui/GroupDialogs.cpp
    src/gui/FileTransfers.cpp
    src/gui/Recovery.cpp)
target_include_directories(GraphiteStudio PRIVATE resources "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(GraphiteStudio PRIVATE graphite_core graphite_imgui Threads::Threads)

add_library(graphite_native_accessibility STATIC src/gui/NativeAccessibility.cpp)
target_include_directories(graphite_native_accessibility PUBLIC include)
target_link_libraries(graphite_native_accessibility PRIVATE graphite_imgui)
target_link_libraries(GraphiteStudio PRIVATE graphite_native_accessibility)
option(GRAPHITE_ENABLE_ATSPI "Expose native Linux accessibility through ATK/AT-SPI" ON)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND GRAPHITE_ENABLE_ATSPI)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(GRAPHITE_ATK QUIET IMPORTED_TARGET atk>=2.46 atk-bridge-2.0>=2.46)
    endif()
    if(TARGET PkgConfig::GRAPHITE_ATK)
        target_compile_definitions(graphite_native_accessibility PRIVATE GRAPHITE_HAVE_LINUX_ATSPI)
        target_link_libraries(graphite_native_accessibility PRIVATE PkgConfig::GRAPHITE_ATK)
        message(STATUS "Graphite Studio native accessibility: ATK/AT-SPI enabled.")
    else()
        message(STATUS "ATK development libraries not found; Graphite Studio builds without the native AT-SPI bridge.")
    endif()
endif()
if(WIN32)
    target_link_libraries(GraphiteStudio PRIVATE comctl32)
elseif(UNIX AND NOT APPLE AND GLFW_BUILD_X11)
    find_package(X11 QUIET)
    if(TARGET X11::Xi)
        target_sources(GraphiteStudio PRIVATE src/gui/X11TabletState.cpp)
        target_compile_definitions(GraphiteStudio PRIVATE GRAPHITE_TABLET_X11)
        target_link_libraries(GraphiteStudio PRIVATE X11::X11 X11::Xi)
    endif()
endif()
if(MINGW)
    target_link_options(GraphiteStudio PRIVATE -municode)
endif()

option(GRAPHITE_BUILD_AGENT "Build the local CLI and MCP server" ON)
if(GRAPHITE_BUILD_AGENT)
    set(JSON_BuildTests OFF CACHE BOOL "")
    FetchContent_Declare(nlohmann_json
        GIT_REPOSITORY https://github.com/nlohmann/json.git
        GIT_TAG v3.12.0
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(nlohmann_json)
    add_library(graphite_agent_core STATIC src/agent/OutputJobs.cpp src/agent/EditorHost.cpp src/agent/Graphics.cpp src/agent/LiveTransport.cpp src/agent/LiveSession.cpp)
    target_link_libraries(graphite_agent_core PUBLIC graphite_core glfw nlohmann_json::nlohmann_json PRIVATE Threads::Threads)
    add_executable(graphite-agent src/agent/Main.cpp)
    target_link_libraries(graphite-agent PRIVATE graphite_agent_core)
    target_sources(GraphiteStudio PRIVATE src/gui/AgentReview.cpp)
    target_compile_definitions(GraphiteStudio PRIVATE GRAPHITE_LIVE_AGENT)
    target_link_libraries(GraphiteStudio PRIVATE graphite_agent_core)
    if(MINGW)
        target_link_options(graphite-agent PRIVATE -municode)
    endif()
endif()

option(GRAPHITE_REQUIRE_BGFX_TESTS "Fail the test suite if a required BGFX backend cannot be initialized" OFF)

if(BUILD_TESTING)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_executable(graphite_accessibility_tests tests/AccessibilityTests.cpp src/gui/Accessibility.cpp)
    target_include_directories(graphite_accessibility_tests PRIVATE include)
    target_link_libraries(graphite_accessibility_tests PRIVATE graphite_imgui)
    add_test(NAME editor-accessibility-settings COMMAND graphite_accessibility_tests)
    if(UNIX AND NOT APPLE AND GLFW_BUILD_X11 AND TARGET X11::Xi)
        add_executable(graphite_x11_tablet_tests tests/X11TabletTests.cpp src/gui/X11TabletState.cpp)
        target_include_directories(graphite_x11_tablet_tests PRIVATE src/gui)
        target_link_libraries(graphite_x11_tablet_tests PRIVATE graphite_core X11::Xi)
        add_test(NAME editor-x11-tablet-adapter COMMAND graphite_x11_tablet_tests)
    endif()
    add_executable(graphite_tests tests/EditorTests.cpp)
    target_link_libraries(graphite_tests PRIVATE graphite_core glfw)
    add_test(NAME editor-core COMMAND graphite_tests)
    add_test(NAME graphics-bgfx-only COMMAND Python3::Interpreter
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/NoLegacyGraphics.py" "${CMAKE_CURRENT_SOURCE_DIR}")
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        foreach(backend IN ITEMS opengl vulkan)
            add_test(NAME "editor-bgfx-${backend}" COMMAND graphite_tests --gpu)
            set_tests_properties("editor-bgfx-${backend}" PROPERTIES ENVIRONMENT "GRAPHITE_BACKEND=${backend}" TIMEOUT 125)
            if(NOT GRAPHITE_REQUIRE_BGFX_TESTS)
                set_tests_properties("editor-bgfx-${backend}" PROPERTIES SKIP_RETURN_CODE 77)
            endif()
        endforeach()
        add_test(NAME graphics-bgfx-cross-backend COMMAND Python3::Interpreter
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/BgfxCrossBackend.py" $<TARGET_FILE:graphite_tests>)
        set_tests_properties(graphics-bgfx-cross-backend PROPERTIES TIMEOUT 90)
        if(NOT GRAPHITE_REQUIRE_BGFX_TESTS)
            set_tests_properties(graphics-bgfx-cross-backend PROPERTIES SKIP_RETURN_CODE 77)
        endif()
    endif()
    add_executable(graphite_recovery_worker_tests tests/RecoveryWorkerTests.cpp)
    target_link_libraries(graphite_recovery_worker_tests PRIVATE graphite_core Threads::Threads)
    add_test(NAME recovery-worker COMMAND graphite_recovery_worker_tests)
    set_tests_properties(recovery-worker PROPERTIES TIMEOUT 20)
    add_executable(graphite_project_integrity tests/ProjectIntegrity.cpp)
    target_link_libraries(graphite_project_integrity PRIVATE graphite_core)
    if(MINGW)
        target_link_options(graphite_project_integrity PRIVATE -municode)
    endif()
    add_test(NAME project-integrity COMMAND Python3::Interpreter
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/ProjectIntegrity.py $<TARGET_FILE:graphite_project_integrity>)
    set_tests_properties(project-integrity PROPERTIES TIMEOUT 25)
    if(GRAPHITE_BUILD_AGENT)
        target_link_libraries(graphite_tests PRIVATE graphite_agent_core)
        target_include_directories(graphite_tests PRIVATE src/agent)
        target_compile_definitions(graphite_tests PRIVATE GRAPHITE_LIVE_AGENT)
        add_test(NAME agent-protocol COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/AgentTests.py $<TARGET_FILE:graphite-agent>)
        add_test(NAME agent-output-jobs COMMAND Python3::Interpreter
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/OutputJobTests.py $<TARGET_FILE:graphite-agent>)
        set_tests_properties(agent-output-jobs PROPERTIES TIMEOUT 30)
        if(GRAPHITE_REQUIRE_BGFX_TESTS)
            add_test(NAME agent-output-jobs-bgfx COMMAND Python3::Interpreter
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/OutputJobTests.py $<TARGET_FILE:graphite-agent> --gpu)
            set_tests_properties(agent-output-jobs-bgfx PROPERTIES TIMEOUT 30)
        endif()
        add_test(NAME agent-contract COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/ContractTests.py $<TARGET_FILE:graphite-agent>)
    endif()
endif()

option(GRAPHITE_BUILD_BENCHMARKS "Build the A08 desktop performance benchmark" OFF)
if(GRAPHITE_BUILD_BENCHMARKS)
    add_executable(graphite-benchmark benchmarks/EditorBenchmark.cpp)
    target_link_libraries(graphite-benchmark PRIVATE graphite_core glfw)
    if(WIN32)
        target_link_libraries(graphite-benchmark PRIVATE psapi)
    endif()
endif()
