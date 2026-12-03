add_executable(GraphiteWeb src/WebSession.cpp)
target_link_libraries(GraphiteWeb PRIVATE graphite_document)
set_target_properties(GraphiteWeb PROPERTIES
    OUTPUT_NAME graphite-core SUFFIX .js RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/site")
target_compile_options(graphite_document PRIVATE -fexceptions)
target_compile_options(GraphiteWeb PRIVATE -fexceptions)
target_link_options(GraphiteWeb PRIVATE --bind -fexceptions --no-entry
    -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=web
    -sALLOW_MEMORY_GROWTH=1 -sMAXIMUM_MEMORY=536870912 -sFILESYSTEM=1
    "-sEXPORTED_RUNTIME_METHODS=['FS']")
