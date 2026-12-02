if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT GLFW_BUILD_X11 OR NOT BUILD_TESTING)
    message(FATAL_ERROR "The BGFX parity experiment requires Linux, GLFW X11 and BUILD_TESTING")
endif()

# This optional target cannot alter the production OpenGL edit/agent paths.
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

set(shader_source "${PROJECT_SOURCE_DIR}/tests/bgfx/shaders")
set(shader_output "${CMAKE_CURRENT_BINARY_DIR}/bgfx-shaders")
set(compiled_shaders)
foreach(profile IN ITEMS glsl spirv)
    if(profile STREQUAL "glsl")
        set(shader_profile 430)
    else()
        set(shader_profile spirv)
    endif()
    foreach(type IN ITEMS vertex fragment)
        if(type STREQUAL "vertex")
            set(shader vs_composite)
        else()
            set(shader fs_composite)
        endif()
        set(output "${shader_output}/${profile}/${shader}.bin")
        add_custom_command(OUTPUT "${output}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${shader_output}/${profile}"
            COMMAND "${graphite_shaderc}" -f "${shader_source}/${shader}.sc" -o "${output}"
                --type "${type}" --platform linux --profile "${shader_profile}"
                --varyingdef "${shader_source}/varying.def.sc" -i "${bgfx_shader_include}"
            DEPENDS "${graphite_shaderc}" "${shader_source}/${shader}.sc" "${shader_source}/varying.def.sc"
                    "${bgfx_shader_include}/bgfx_shader.sh"
            VERBATIM)
        list(APPEND compiled_shaders "${output}")
    endforeach()
endforeach()
add_custom_target(graphite-bgfx-shaders DEPENDS ${compiled_shaders})
add_executable(graphite-bgfx-parity tests/bgfx/Parity.cpp tests/bgfx/Renderer.cpp)
add_dependencies(graphite-bgfx-parity graphite-bgfx-shaders)
target_link_libraries(graphite-bgfx-parity PRIVATE graphite_core glfw bgfx)
foreach(renderer IN ITEMS opengl vulkan)
    add_test(NAME "parity-bgfx-${renderer}" COMMAND Python3::Interpreter
        "${PROJECT_SOURCE_DIR}/tests/bgfx/Compare.py" $<TARGET_FILE:graphite-bgfx-parity>
        "${shader_output}" "${renderer}")
    set_tests_properties("parity-bgfx-${renderer}" PROPERTIES TIMEOUT 160)
endforeach()
