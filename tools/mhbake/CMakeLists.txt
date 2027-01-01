# Developer tool, only needed to make new body files. See docs/ART_PIPELINE.md.
add_executable(mhbake EXCLUDE_FROM_ALL mhbake.cpp)
target_link_libraries(mhbake PRIVATE neo_gfx)
