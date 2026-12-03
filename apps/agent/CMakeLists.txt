set(JSON_BuildTests OFF CACHE BOOL "")
FetchContent_Declare(nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.12.0
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(nlohmann_json)
add_library(graphite_agent_core STATIC
    src/EditorEdits.cpp
    src/EditorHost.cpp
    src/EditorInspection.cpp
    src/EditorSchema.cpp
    src/Graphics.cpp
    src/LiveSession.cpp
    src/LiveTransport.cpp
    src/OutputJobs.cpp
    src/PaintEdits.cpp
    src/ProtocolArguments.cpp)
target_include_directories(graphite_agent_core PUBLIC include)
target_link_libraries(graphite_agent_core PUBLIC graphite_render2d glfw nlohmann_json::nlohmann_json PRIVATE Threads::Threads)
add_executable(graphite-agent src/Main.cpp)
target_link_libraries(graphite-agent PRIVATE graphite_agent_core)
if(MINGW)
    target_link_options(graphite-agent PRIVATE -municode)
endif()
