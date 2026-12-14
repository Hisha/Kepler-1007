add_executable(kepler1007 main.cpp)
target_compile_features(kepler1007 PRIVATE cxx_std_20)
target_link_libraries(kepler1007 PRIVATE HishaFramework::Core)
