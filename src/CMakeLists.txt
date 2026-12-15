add_executable(kepler1007 main.cpp)
target_compile_features(kepler1007 PRIVATE cxx_std_20)
target_link_libraries(kepler1007 PRIVATE HishaFramework::Core)

# K1007-002: Host-configured database connectivity application. It is the
# read-only acceptance vehicle for the opt-in live test; it never runs as
# part of the default CTest suite. Threads and MariaDB Connector/C come from
# the HishaFramework::MariaDB documented dependency closure.
add_executable(kepler1007-db-connect db_connect.cpp)
target_compile_features(kepler1007-db-connect PRIVATE cxx_std_20)
target_link_libraries(kepler1007-db-connect PRIVATE
  HishaFramework::DatabaseHost
  HishaFramework::MariaDB)

# K1007-003: schema migration tool — the apply vehicle for V001–V003.
# Every apply is owner-gated; the owner correction of 2026-12-14 authorized
# applying V001–V003 to the development database kepler1007 (former
# decisions D9/D10 are void). This target only builds the tool. It links the
# same documented dependency closure as kepler1007-db-connect (Threads and
# MariaDB Connector/C come from the SDK).
add_executable(kepler1007-schema-migrate
  db/schema_migrate_tool.cpp
  db/migration_runner.cpp)
target_compile_features(kepler1007-schema-migrate PRIVATE cxx_std_20)
target_include_directories(kepler1007-schema-migrate PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kepler1007-schema-migrate PRIVATE
  HishaFramework::DatabaseHost
  HishaFramework::MariaDB)

# K1007-004: astronomical catalog acquisition/import CLI
# (`kepler1007-catalog acquire|verify|plan|import`). Live acquisition uses
# libcurl (decision D-DEP); every database path goes through the installed
# HishaFramework SDK (DatabaseHost + MariaDB closure), never a raw client.
# The `--import` write authorization and the verified DB identity guard live
# in catalog_tool.cpp / importer.cpp (mapping §7).
add_executable(kepler1007-catalog
  catalog/catalog_tool.cpp
  catalog/csv_parser.cpp
  catalog/http_fetch.cpp
  catalog/importer.cpp
  catalog/manifest.cpp
  catalog/normalize.cpp
  catalog/sdk_connection.cpp
  catalog/selection.cpp
  catalog/snapshot.cpp
  catalog/tap_query.cpp
  db/migration_runner.cpp)
target_compile_features(kepler1007-catalog PRIVATE cxx_std_20)
target_include_directories(kepler1007-catalog PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kepler1007-catalog PRIVATE
  HishaFramework::DatabaseHost
  HishaFramework::MariaDB
  CURL::libcurl)
