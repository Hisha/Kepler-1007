cmake_minimum_required(VERSION 3.20)

project(Kepler1007 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Consume the installed HishaFramework SDK only. The prefix is supplied
# externally at configure time via -DCMAKE_PREFIX_PATH=... (or
# HishaFramework_DIR); it is never hardcoded here.
#
# The MariaDB component additionally requires a shared MariaDB Connector/C
# >= 3.4.11, whose prefix is likewise supplied externally via
# -DMariaDBConnectorC_ROOT=... and never hardcoded here. Threads and the
# connector come from the SDK's documented dependency closure.
find_package(HishaFramework 0.2 CONFIG REQUIRED
  COMPONENTS Core DatabaseHost MariaDB)

# Opt-in live database acceptance test. Default OFF: the live test is never
# registered or run by an unrestricted CTest. It is enabled only in a
# dedicated build directory deliberately configured with
# -DKEPLER_ENABLE_LIVE_DB_TESTS=ON, and even then requires an authorized
# read-only database environment at runtime (see tests/CMakeLists.txt).
option(KEPLER_ENABLE_LIVE_DB_TESTS
  "Register the opt-in live MariaDB acceptance test (requires an authorized read-only database)"
  OFF)

enable_testing()

add_subdirectory(src)
add_subdirectory(tests)
