# The core library is purely C++20 and shared across all platforms
add_library(mtg_core STATIC
    engine/Version.cpp
)

target_include_directories(mtg_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# Add future source files to this target as they are created
