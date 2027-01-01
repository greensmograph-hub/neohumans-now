cmake_minimum_required(VERSION 3.16)
project(neohumans LANGUAGES C CXX)
if(APPLE)
  enable_language(OBJCXX)
  if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET 11.0)
  endif()
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
if(MSVC)
  add_compile_options(/W3 /utf-8)
  add_compile_definitions(NOMINMAX _CRT_SECURE_NO_WARNINGS)
else()
  # -ffp-contract=off keeps the fixed-tick simulation repeatable between compilers.
  add_compile_options(-Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -ffp-contract=off)
endif()

find_package(Threads REQUIRED)

# neo_module(name DEPS a b): one static library per folder in src/. DEPS are the only other
# modules its code may include. tests/layering_test.cpp enforces the same list.
function(neo_module name)
  cmake_parse_arguments(M "" "" "DEPS" ${ARGN})
  file(GLOB srcs CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
  add_library(neo_${name} STATIC ${srcs})
  target_include_directories(neo_${name} PUBLIC ${PROJECT_SOURCE_DIR}/src)
  foreach(d ${M_DEPS})
    target_link_libraries(neo_${name} PUBLIC neo_${d})
  endforeach()
endfunction()

foreach(m core platform voxel nav world gfx combat game client app)
  add_subdirectory(src/${m})
endforeach()
# The combat-rules module is developed on its own and picked up when present.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/combat/CMakeLists.txt)
  add_subdirectory(combat)
endif()

add_subdirectory(tools/mhbake)
add_subdirectory(tools/fxview)
enable_testing()
add_subdirectory(tests)
