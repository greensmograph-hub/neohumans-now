add_library(neo_speedtest STATIC benchmark.cpp benchmark.h)   # apart, so that the tests can reach it
target_link_libraries(neo_speedtest PUBLIC neo_client)
add_executable(neohumans main.cpp)
target_link_libraries(neohumans PRIVATE neo_creator neo_lair neo_garage neo_warmap neo_speedtest)
target_compile_definitions(neohumans PRIVATE NEO_SOURCE_ASSETS="${PROJECT_SOURCE_DIR}/assets" NEO_VERSION="${NEO_VERSION}")
option(NEO_PACKAGE "Build for players: no console window on Windows" OFF)
if(NEO_PACKAGE AND WIN32)
  set_target_properties(neohumans PROPERTIES WIN32_EXECUTABLE ON)
  if(MSVC)
    target_link_options(neohumans PRIVATE /ENTRY:mainCRTStartup)
  endif()
endif()
if(MINGW)
  target_link_options(neohumans PRIVATE -static)
endif()
# Every build, not only when the program itself changed, so that an edited data file always shows.
add_custom_target(neo_assets ALL
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:neohumans>/assets
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/combat/data $<TARGET_FILE_DIR:neohumans>/assets/combat)
