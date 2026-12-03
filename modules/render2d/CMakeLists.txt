# Pin the CPU antialiasing adapter. No JIT or graphics backend dependency enters the document library.
set(BLEND2D_STATIC ON CACHE BOOL "" FORCE)
set(BLEND2D_NO_JIT ON CACHE BOOL "" FORCE)
set(BLEND2D_NO_INSTALL ON CACHE BOOL "" FORCE)
FetchContent_Declare(graphite_blend2d
    GIT_REPOSITORY https://github.com/blend2d/blend2d.git
    GIT_TAG 58ca9460b4138af6e793184682e9324e0a8053b2)
FetchContent_MakeAvailable(graphite_blend2d)

add_library(graphite_render2d STATIC
    src/Compositor.cpp src/CompositePass.cpp src/CompositeEdits.cpp src/CompositeExport.cpp src/RasterTextures.cpp src/VisibleSmudge.cpp src/VectorRaster.cpp)
target_include_directories(graphite_render2d PUBLIC include)
target_link_libraries(graphite_render2d PUBLIC graphite_document graphite_gfx PRIVATE blend2d::blend2d)
