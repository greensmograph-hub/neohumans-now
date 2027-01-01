add_executable(fxview fxview.cpp)
target_link_libraries(fxview PRIVATE neo_client)
target_compile_definitions(fxview PRIVATE NEO_SOURCE_ASSETS="${PROJECT_SOURCE_DIR}/assets")
