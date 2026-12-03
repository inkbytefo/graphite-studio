add_library(graphite_document STATIC
    src/model/Document.cpp src/model/Layer.cpp src/model/LayerStack.cpp
    src/model/LayerTopology.cpp src/model/HistoryManager.cpp src/model/Vector.cpp
    src/editing/BrushEngine.cpp src/editing/Selection.cpp
    src/editing/RasterPaint.cpp src/editing/Gradient.cpp src/editing/BrushPath.cpp
    src/editing/BrushTipTexture.cpp
    src/editing/BrushDynamics.cpp src/editing/BrushLibrary.cpp
    src/editing/DocumentCommands.cpp src/editing/GroupOperations.cpp
    src/storage/ProjectFile.cpp src/storage/VectorSvg.cpp src/storage/PathText.cpp
    src/storage/Image.cpp src/storage/StagedFile.cpp src/storage/RecoveryWrite.cpp)
target_include_directories(graphite_document PUBLIC include PRIVATE "${PROJECT_SOURCE_DIR}")
target_link_libraries(graphite_document PRIVATE Threads::Threads)
