add_library(graphite_render2d STATIC
    src/Compositor.cpp src/CompositePass.cpp src/CompositeEdits.cpp src/CompositeExport.cpp src/RasterTextures.cpp src/VisibleSmudge.cpp)
target_include_directories(graphite_render2d PUBLIC include)
target_link_libraries(graphite_render2d PUBLIC graphite_document graphite_gfx)
