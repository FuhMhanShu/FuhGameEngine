cmake_minimum_required(VERSION 3.20)
project(FuhGamePackageConsumer LANGUAGES CXX)

# Configure independently so a missing header, dependency or exported target
# in the installed package is visible to CI just as it would be to a game.
find_package(FuhGameEngine CONFIG REQUIRED)
add_executable(package_consumer main.cpp)
target_link_libraries(package_consumer PRIVATE FuhGameEngine::fuhgameengine)
target_compile_definitions(package_consumer PRIVATE EXPECTED_ENGINE_VERSION="${FuhGameEngine_VERSION}")
enable_testing()
add_test(NAME installed_package COMMAND package_consumer)

# External native gameplay module: only the installed headers and library.
add_executable(native_module_consumer native_module.cpp)
target_link_libraries(native_module_consumer PRIVATE FuhGameEngine::fuhgameengine)
add_test(NAME installed_native_module COMMAND native_module_consumer)
