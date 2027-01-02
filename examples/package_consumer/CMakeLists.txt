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

# Headless quest interpreter using only the installed SDK.
add_executable(quest_runtime_consumer quest_runtime.cpp)
target_link_libraries(quest_runtime_consumer PRIVATE FuhGameEngine::fuhgameengine)
add_test(NAME installed_quest_runtime COMMAND quest_runtime_consumer)

# A game of another kind: its module brings its own event, decision, fact,
# action and objective for the quest in examples/greenhouse.
add_executable(greenhouse_consumer greenhouse.cpp)
target_link_libraries(greenhouse_consumer PRIVATE FuhGameEngine::fuhgameengine)
add_test(NAME installed_greenhouse COMMAND greenhouse_consumer "${CMAKE_CURRENT_LIST_DIR}/../greenhouse")

# A cutscene with a choice and a film, without window and graphics card.
add_executable(cutscene_consumer cutscene.cpp)
target_link_libraries(cutscene_consumer PRIVATE FuhGameEngine::fuhgameengine)
add_test(NAME installed_cutscene COMMAND cutscene_consumer "${CMAKE_CURRENT_LIST_DIR}/../cutscene_demo")

# The optional graphical SDK is exported like the core engine library.
if(TARGET FuhGameEngine::fuhgame_hosts)
    add_executable(desktop_module_consumer desktop_module.cpp)
    target_link_libraries(desktop_module_consumer PRIVATE FuhGameEngine::fuhgame_hosts)
    add_test(NAME installed_native_desktop COMMAND ${CMAKE_COMMAND}
        "-DHOST=$<TARGET_FILE:desktop_module_consumer>"
        "-DPROJECT=${CMAKE_CURRENT_LIST_DIR}/../native_modules_demo"
        -P "${CMAKE_CURRENT_LIST_DIR}/native_desktop_smoke.cmake")
endif()
