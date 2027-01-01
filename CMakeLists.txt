cmake_minimum_required(VERSION 3.16)
project(neohumans LANGUAGES C CXX)
# The version is the first "## 1.2.3" heading of CHANGELOG.md, so the number and the list cannot disagree.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS CHANGELOG.md)
file(STRINGS CHANGELOG.md NEO_VERSION REGEX "^## [0-9]+\\.[0-9]+\\.[0-9]+" LIMIT_COUNT 1)
if(NOT NEO_VERSION MATCHES "^## ([0-9]+\\.[0-9]+\\.[0-9]+)")
  message(FATAL_ERROR "CHANGELOG.md needs a version heading such as: ## 0.1.0 (2027-01-01)")
endif()
set(NEO_VERSION ${CMAKE_MATCH_1})
message(STATUS "Neohumans ${NEO_VERSION}")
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

foreach(m core platform voxel nav world gfx audio combat game beast client creator lair app)
  add_subdirectory(src/${m})
endforeach()
add_subdirectory(combat)  # the combat rules, which also build on their own

add_subdirectory(tools/mhbake)
add_subdirectory(tools/fxview)
enable_testing()
add_subdirectory(tests)
