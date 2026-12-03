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

set(brand_header "${CMAKE_CURRENT_BINARY_DIR}/GraphiteBrandData.h")
add_custom_command(
    OUTPUT "${brand_header}"
    COMMAND "${CMAKE_COMMAND}" "-DASSETS=${PROJECT_SOURCE_DIR}/resources"
        "-DOUTPUT=${brand_header}" -P "${PROJECT_SOURCE_DIR}/cmake/EmbedBrandAssets.cmake"
    DEPENDS ${PROJECT_SOURCE_DIR}/resources/icons-atlas.png ${PROJECT_SOURCE_DIR}/resources/graphite_logo.png ${PROJECT_SOURCE_DIR}/resources/logo2.png
        ${PROJECT_SOURCE_DIR}/resources/startup-study.jpg "${PROJECT_SOURCE_DIR}/cmake/EmbedBrandAssets.cmake"
    VERBATIM)

add_executable(GraphiteStudio
    "${brand_header}"
    main.cpp
    src/shell/Application.cpp
    src/design/ImGuiRenderer.cpp
    src/workspace/CanvasView.cpp
    src/workspace/CanvasInput.cpp
    src/workspace/CanvasCrop.cpp
    src/workspace/CanvasDrawing.cpp
    src/workspace/PaintDraft.cpp
    src/workspace/ReferencePanel.cpp
    src/workspace/NavigatorPanel.cpp
    src/workspace/BrushStudioPanel.cpp
    src/workspace/BrushStudioCatalog.cpp
    src/workspace/BrushStudioPreview.cpp
    src/input/TabletInput.cpp
    src/design/Theme.cpp
    src/design/WorkspaceThemes.cpp
    src/workspace/Appearance.cpp
    src/workspace/BrushShelf.cpp
    src/workspace/BlueprintGuides.cpp
    src/workspace/PrintroomProof.cpp
    src/accessibility/Accessibility.cpp
    src/accessibility/AccessibilityPanel.cpp
    src/workspace/GraphicsSettings.cpp
    src/design/BrandAssets.cpp
    src/shell/StartupScreen.cpp
    src/shell/WelcomeScreen.cpp
    src/shell/RecentProjects.cpp
    src/shell/DocumentPresets.cpp
    src/workspace/Workspace.cpp
    src/workspace/WorkspaceCommands.cpp
    src/workspace/WorkspaceDocuments.cpp
    src/workspace/WorkspaceLayout.cpp
    src/workspace/WorkspaceTabs.cpp
    src/workspace/Toolbar.cpp
    src/workspace/EditorPanels.cpp
    src/workspace/ToneControls.cpp
    src/workspace/EditorDialogs.cpp
    src/workspace/GroupDialogs.cpp
    src/workspace/FileTransfers.cpp
    src/workspace/Recovery.cpp)
target_include_directories(GraphiteStudio PRIVATE "${PROJECT_SOURCE_DIR}/resources" "${CMAKE_CURRENT_BINARY_DIR}")
target_include_directories(GraphiteStudio PRIVATE include)
target_link_libraries(GraphiteStudio PRIVATE graphite_render2d graphite_platform graphite_settings graphite_imgui Threads::Threads)

add_library(graphite_native_accessibility STATIC src/accessibility/NativeAccessibility.cpp)
target_include_directories(graphite_native_accessibility PUBLIC include)
target_link_libraries(graphite_native_accessibility PRIVATE graphite_imgui graphite_document)
target_link_libraries(GraphiteStudio PRIVATE graphite_native_accessibility)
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
    if(TARGET X11::Xi)
        target_sources(GraphiteStudio PRIVATE src/input/X11TabletState.cpp)
        target_compile_definitions(GraphiteStudio PRIVATE GRAPHITE_TABLET_X11)
        target_link_libraries(GraphiteStudio PRIVATE X11::X11 X11::Xi)
    endif()
endif()
if(MINGW)
    target_link_options(GraphiteStudio PRIVATE -municode)
endif()


if(TARGET graphite_agent_core)
    target_sources(GraphiteStudio PRIVATE src/workspace/AgentReview.cpp)
    target_compile_definitions(GraphiteStudio PRIVATE GRAPHITE_LIVE_AGENT)
    target_link_libraries(GraphiteStudio PRIVATE graphite_agent_core)
endif()
