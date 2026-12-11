cmake_minimum_required(VERSION 3.20)
project(FuhGameEngine VERSION 0.1.0 LANGUAGES CXX)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(FUHGAME_FUHGLGRAPHICS_DIR "" CACHE PATH "Optional local FuhGlGraphics checkout")
set(FUHGAME_FUHGLGRAPHICS_GIT_TAG a8a2936d4edeb70c9c0c5cd1ec374dbcd10a9ed8 CACHE STRING
    "FuhGlGraphics revision used when fetching sources")
set(FUHGLGRAPHICS_FUHGLCORE_GIT_TAG 2dea2539a518769685e093e6f28e35844b8e7ff4 CACHE STRING
    "FuhGLCore revision used by the FuhGlGraphics fetch fallback")

if(NOT FUHGAME_FUHGLGRAPHICS_DIR AND NOT TARGET FuhGlGraphics::fuhglgraphics)
    find_package(FuhGlGraphics CONFIG QUIET)
endif()
if(NOT TARGET FuhGlGraphics::fuhglgraphics)
    # An engine build only needs the upstream libraries. Keep these options
    # overridable for developers working on the graphics project alongside it.
    option(FUHGLGRAPHICS_BUILD_TESTS "Build upstream graphics tests" OFF)
    option(FUHGLGRAPHICS_BUILD_TOOLS "Build upstream graphics tools" OFF)
    option(FUHGLGRAPHICS_BUILD_EXAMPLES "Build upstream graphics examples" OFF)
    if(FUHGAME_FUHGLGRAPHICS_DIR)
        add_subdirectory("${FUHGAME_FUHGLGRAPHICS_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/_deps/fuhglgraphics")
    else()
        include(FetchContent)
        FetchContent_Declare(FuhGlGraphics
            GIT_REPOSITORY https://github.com/FuhMhanShu/FuhGlGraphics.git
            GIT_TAG ${FUHGAME_FUHGLGRAPHICS_GIT_TAG})
        FetchContent_MakeAvailable(FuhGlGraphics)
    endif()
endif()

add_library(fuhgameengine STATIC src/version.cpp src/fixed_step_clock.cpp src/random_stream.cpp src/configuration.cpp src/platform/application.cpp
    src/entity/registry.cpp src/entity/scene_binding.cpp src/entity/system_schedule.cpp
    src/physics/collision_world.cpp src/physics/triangle_bvh.cpp src/physics/chunk_collision.cpp src/physics/character_controller.cpp src/gameplay/third_person_camera.cpp src/gameplay/procedural_avatar.cpp
    src/project/manifest.cpp src/project/component_schema.cpp src/project/prefab.cpp)
add_library(FuhGameEngine::fuhgameengine ALIAS fuhgameengine)
target_compile_features(fuhgameengine PUBLIC cxx_std_17)
set_target_properties(fuhgameengine PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON)
target_include_directories(fuhgameengine PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>")
target_compile_definitions(fuhgameengine PRIVATE FUHGAME_VERSION_STRING="${PROJECT_VERSION}")
target_link_libraries(fuhgameengine PUBLIC FuhGlGraphics::fuhglgraphics)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" AND NOT MSVC)
    target_compile_options(fuhgameengine PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off -fstack-protector-strong)
endif()

set(engine_package_dir "${CMAKE_INSTALL_LIBDIR}/cmake/FuhGameEngine")
install(TARGETS fuhgameengine EXPORT FuhGameEngineTargets ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
install(FILES LICENSE THIRD_PARTY.md DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/FuhGameEngine")
install(DIRECTORY licenses/ DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/FuhGameEngine/licenses")
install(DIRECTORY include/ DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
install(EXPORT FuhGameEngineTargets NAMESPACE FuhGameEngine:: DESTINATION "${engine_package_dir}")
configure_package_config_file(cmake/FuhGameEngineConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/FuhGameEngineConfig.cmake" INSTALL_DESTINATION "${engine_package_dir}")
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/FuhGameEngineConfigVersion.cmake"
    COMPATIBILITY SameMinorVersion)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/FuhGameEngineConfig.cmake"
              "${CMAKE_CURRENT_BINARY_DIR}/FuhGameEngineConfigVersion.cmake" DESTINATION "${engine_package_dir}")

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    add_executable(fuhgame_hello_world examples/hello_world/main.cpp)
    target_link_libraries(fuhgame_hello_world PRIVATE FuhGameEngine::fuhgameengine)
    add_executable(fuhgame_walk_world examples/walk_world/main.cpp)
    target_link_libraries(fuhgame_walk_world PRIVATE FuhGameEngine::fuhgameengine)
    add_executable(fuhgame_project_manifest_demo examples/project_manifest/main.cpp)
    target_link_libraries(fuhgame_project_manifest_demo PRIVATE FuhGameEngine::fuhgameengine)
    add_executable(fuhgame_prefab_demo examples/prefab/main.cpp)
    target_link_libraries(fuhgame_prefab_demo PRIVATE FuhGameEngine::fuhgameengine)
    include(CTest)
    if(BUILD_TESTING)
        add_executable(fixed_step_test tests/fixed_step_test.cpp)
        target_link_libraries(fixed_step_test PRIVATE FuhGameEngine::fuhgameengine)
        add_test(NAME gameplay_fixed_step COMMAND fixed_step_test)
        add_executable(random_stream_test tests/random_stream_test.cpp)
        target_link_libraries(random_stream_test PRIVATE FuhGameEngine::fuhgameengine)
        add_test(NAME gameplay_random_stream COMMAND random_stream_test)
        add_executable(configuration_test tests/configuration_test.cpp)
        target_link_libraries(configuration_test PRIVATE FuhGameEngine::fuhgameengine)
        add_test(NAME engine_configuration COMMAND configuration_test "${CMAKE_CURRENT_SOURCE_DIR}/tests/configuration.json")
        add_executable(application_test tests/application_test.cpp)
        target_link_libraries(application_test PRIVATE FuhGameEngine::fuhgameengine)
        add_test(NAME headless_application COMMAND application_test)
        add_executable(entity_registry_test tests/entity_registry_test.cpp)
        target_link_libraries(entity_registry_test PRIVATE FuhGameEngine::fuhgameengine)
        add_test(NAME entity_registry COMMAND entity_registry_test)
        add_executable(scene_binding_test tests/scene_binding_test.cpp)
        target_link_libraries(scene_binding_test PRIVATE FuhGameEngine::fuhgameengine)
        add_test(NAME entity_scene_binding COMMAND scene_binding_test)
        add_executable(system_schedule_test tests/system_schedule_test.cpp)
        target_link_libraries(system_schedule_test PRIVATE FuhGameEngine::fuhgameengine)
        add_test(NAME entity_system_schedule COMMAND system_schedule_test)
        add_executable(character_controller_test tests/character_controller_test.cpp)
        target_link_libraries(character_controller_test PRIVATE FuhGameEngine::fuhgameengine)
        add_test(NAME physics_character_controller COMMAND character_controller_test)
        add_executable(chunk_collision_test tests/chunk_collision_test.cpp)
        target_link_libraries(chunk_collision_test PRIVATE FuhGameEngine::fuhgameengine)
        add_test(NAME physics_chunk_collision COMMAND chunk_collision_test)
        add_executable(procedural_avatar_test tests/procedural_avatar_test.cpp)
        target_link_libraries(procedural_avatar_test PRIVATE FuhGameEngine::fuhgameengine)
        add_test(NAME gameplay_procedural_avatar COMMAND procedural_avatar_test)
        add_executable(project_manifest_test tests/project_manifest_test.cpp)
        target_link_libraries(project_manifest_test PRIVATE FuhGameEngine::fuhgameengine)
        add_test(NAME project_manifest COMMAND project_manifest_test)
        add_executable(prefab_test tests/prefab_test.cpp)
        target_link_libraries(prefab_test PRIVATE FuhGameEngine::fuhgameengine)
        add_test(NAME project_prefab COMMAND prefab_test)
        set_tests_properties(headless_application gameplay_fixed_step gameplay_random_stream engine_configuration
            entity_registry entity_scene_binding entity_system_schedule physics_character_controller physics_chunk_collision gameplay_procedural_avatar project_manifest project_prefab PROPERTIES LABELS unit)
    endif()
endif()
