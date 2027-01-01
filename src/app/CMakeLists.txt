add_executable(neohumans main.cpp)
target_link_libraries(neohumans PRIVATE neo_creator)
target_compile_definitions(neohumans PRIVATE NEO_SOURCE_ASSETS="${PROJECT_SOURCE_DIR}/assets")
if(MINGW)
  target_link_options(neohumans PRIVATE -static)
endif()
add_custom_command(TARGET neohumans POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:neohumans>/assets
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/combat/data $<TARGET_FILE_DIR:neohumans>/assets/combat)
