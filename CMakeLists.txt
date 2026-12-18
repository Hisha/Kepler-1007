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
# K1007-005: the Runtime component provides StandaloneRuntime (process
# lifecycle, signal management, exit-status mapping) and its RuntimeConfig
# dependency provides typed configuration for kepler1007-server.
find_package(HishaFramework 0.2 CONFIG REQUIRED
  COMPONENTS Core DatabaseHost MariaDB Runtime)

# K1007-004: libcurl is the HTTPS client for NASA Exoplanet Archive
# acquisition only (decision D-DEP). Database access remains
# HishaFramework-only. Discovery is REQUIRED: the catalog tool cannot be
# built without it. The prefix/toolchain is supplied externally, as for the
# SDK.
find_package(CURL REQUIRED)

# Opt-in live database acceptance test. Default OFF: the live test is never
# registered or run by an unrestricted CTest. It is enabled only in a
# dedicated build directory deliberately configured with
# -DKEPLER_ENABLE_LIVE_DB_TESTS=ON, and even then requires an authorized
# read-only database environment at runtime (see tests/CMakeLists.txt).
option(KEPLER_ENABLE_LIVE_DB_TESTS
  "Register the opt-in live MariaDB acceptance test (requires an authorized read-only database)"
  OFF)

# Opt-in live schema integration test (K1007-003). Default OFF: the test is
# never registered or run by an unrestricted CTest. It is enabled only in a
# dedicated build directory deliberately configured with
# -DKEPLER_ENABLE_SCHEMA_TESTS=ON, and even then requires the owner-authorized
# development-database environment at runtime (KEPLER_DB_* variables; owner
# correction 2026-12-14 — `kepler1007` IS the development database; see
# tests/CMakeLists.txt).
option(KEPLER_ENABLE_SCHEMA_TESTS
  "Register the opt-in live schema integration test (requires the authorized development database kepler1007)"
  OFF)

option(KEPLER_ENABLE_ASTEROID_DB_TESTS
  "Register opt-in mutating asteroid acceptance tests (requires authorized local kepler1007)"
  OFF)

enable_testing()

add_subdirectory(src)
add_subdirectory(tests)
