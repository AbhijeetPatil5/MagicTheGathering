cmake_minimum_required(VERSION 3.20)
project(MagicTheGathering VERSION 1.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED True)

# Disable fast-math as per DESIGN.md requirement
if(MSVC)
    add_compile_options(/fp:precise)
else()
    add_compile_options(-fno-fast-math)
endif()

add_subdirectory(core)

# Add the Android UI wrapper code so it builds together
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/platform/android/app/src/main/cpp")
    add_subdirectory(platform/android/app/src/main/cpp)
endif()
