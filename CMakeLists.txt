cmake_minimum_required(VERSION 3.20)

project(Kepler1007 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Consume the installed HishaFramework SDK only. The prefix is supplied
# externally at configure time via -DCMAKE_PREFIX_PATH=... (or
# HishaFramework_DIR); it is never hardcoded here.
find_package(HishaFramework 0.2 CONFIG REQUIRED COMPONENTS Core)

enable_testing()

add_subdirectory(src)
add_subdirectory(tests)
