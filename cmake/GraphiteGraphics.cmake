set(GRAPHITE_BGFX_HOST_SHADERC "" CACHE FILEPATH "Host shaderc built from the pinned BGFX sources")
if(GRAPHITE_BGFX_HOST_SHADERC)
    if(NOT EXISTS "${GRAPHITE_BGFX_HOST_SHADERC}")
        message(FATAL_ERROR "GRAPHITE_BGFX_HOST_SHADERC does not exist")
    endif()
    set(BGFX_BUILD_TOOLS OFF)
    set(graphite_shaderc "${GRAPHITE_BGFX_HOST_SHADERC}")
else()
    set(BGFX_BUILD_TOOLS ON)
    set(BGFX_BUILD_TOOLS_SHADER ON)
    set(BGFX_BUILD_TOOLS_BIN2C OFF)
    set(BGFX_BUILD_TOOLS_GEOMETRY OFF)
    set(BGFX_BUILD_TOOLS_TEXTURE OFF)
    set(graphite_shaderc bgfx::shaderc)
endif()
set(BGFX_BUILD_EXAMPLES OFF)
set(BGFX_INSTALL OFF)
set(BGFX_WITH_WAYLAND OFF)
set(BGFX_CONFIG_VIDEO OFF)
FetchContent_Declare(graphite_bgfx_cmake
    GIT_REPOSITORY https://github.com/bkaradzic/bgfx.cmake.git
    GIT_TAG cd6768abf9ec4acd4f1a1467a1c216b2a257e068)
FetchContent_MakeAvailable(graphite_bgfx_cmake)
get_directory_property(bgfx_source DIRECTORY "${graphite_bgfx_cmake_SOURCE_DIR}" DEFINITION BGFX_DIR)
set(bgfx_shader_include "${bgfx_source}/src")

set(shader_source "${PROJECT_SOURCE_DIR}/gfx/shaders")
set(compiled_shaders)
if(APPLE)
    set(renderer_profiles metal)
    set(shader_platform osx)
elseif(WIN32)
    set(renderer_profiles glsl spirv dxil)
    set(shader_platform windows)
else()
    set(renderer_profiles glsl spirv)
    set(shader_platform linux)
endif()
foreach(backend IN LISTS renderer_profiles)
    set(profile "${backend}")
    if(backend STREQUAL "glsl")
        set(profile 430)
    elseif(backend STREQUAL "dxil")
        set(profile s_6_0)
    endif()
    foreach(program IN ITEMS composite preview gui)
        foreach(stage IN ITEMS vertex fragment)
            if(stage STREQUAL "fragment")
                set(source "fs_${program}")
            elseif(program STREQUAL "gui")
                set(source vs_gui)
            else()
                set(source vs_fullscreen)
            endif()
            set(output "${CMAKE_CURRENT_BINARY_DIR}/shaders/${backend}/${program}_${stage}.bin")
            add_custom_command(OUTPUT "${output}"
                COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/shaders/${backend}"
                COMMAND "${graphite_shaderc}" -f "${shader_source}/${source}.sc" -o "${output}"
                    --type "${stage}" --platform "${shader_platform}" --profile "${profile}"
                    --varyingdef "${shader_source}/varying.def.sc" -i "${bgfx_shader_include}"
                DEPENDS "${graphite_shaderc}" "${shader_source}/${source}.sc" "${shader_source}/varying.def.sc"
                    "${bgfx_shader_include}/bgfx_shader.sh"
                VERBATIM)
            list(APPEND compiled_shaders "${output}")
        endforeach()
    endforeach()
endforeach()

set(shaders_header "${CMAKE_CURRENT_BINARY_DIR}/GraphiteShaders.h")
add_custom_command(OUTPUT "${shaders_header}"
    COMMAND "${CMAKE_COMMAND}" "-DSHADERS=${compiled_shaders}" "-DOUTPUT=${shaders_header}"
        -P "${PROJECT_SOURCE_DIR}/cmake/EmbedGraphiteShaders.cmake"
    DEPENDS ${compiled_shaders} "${PROJECT_SOURCE_DIR}/cmake/EmbedGraphiteShaders.cmake"
    VERBATIM)
add_library(graphite_gfx STATIC src/gfx/Device.cpp src/gfx/Texture.cpp "${shaders_header}")
target_include_directories(graphite_gfx PUBLIC include PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(graphite_gfx PUBLIC bgfx PRIVATE glfw)
