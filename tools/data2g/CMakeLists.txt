cmake_minimum_required(VERSION 3.24)
project(x6x00_data2g LANGUAGES CXX)

# Only upstream's device-independent HF engine and TNC. No Qt host or radio drivers.
foreach(component PYMODULE TESTS QTAUDIO RIG HOST GUI)
    set(DATA2G_BUILD_${component} OFF CACHE BOOL "" FORCE)
endforeach()
find_package(ZLIB REQUIRED)
add_subdirectory("${DATA2G_SOURCE}/native" native EXCLUDE_FROM_ALL)
add_executable(x6x00-data2g main.cpp)
target_compile_features(x6x00-data2g PRIVATE cxx_std_20)
target_compile_options(x6x00-data2g PRIVATE -Wall -Wextra -ffp-contract=off)
target_link_libraries(x6x00-data2g PRIVATE data2g_core)
