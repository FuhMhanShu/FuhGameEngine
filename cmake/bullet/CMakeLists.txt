# Build only the pinned Bullet CPU modules. Avoid Bullet's top-level legacy
# CMake project (old policy versions, demo/GL/Python dependencies).
# Scope these variables to this directory; never change parent build options.
include(FetchContent)
if(FUHGAME_BULLET_DIR)
    set(BULLET_PHYSICS_SOURCE_DIR "${FUHGAME_BULLET_DIR}")
else()
    FetchContent_Declare(fuhgame_bullet
        GIT_REPOSITORY "${FUHGAME_BULLET_REPOSITORY}"
        GIT_TAG "${FUHGAME_BULLET_GIT_TAG}"
        # The source tree is populated without invoking the upstream root CMake.
        SOURCE_SUBDIR _fuhgame_no_root_project)
    FetchContent_MakeAvailable(fuhgame_bullet)
    set(BULLET_PHYSICS_SOURCE_DIR "${fuhgame_bullet_SOURCE_DIR}")
endif()
if(NOT EXISTS "${BULLET_PHYSICS_SOURCE_DIR}/src/btBulletDynamicsCommon.h")
    message(FATAL_ERROR "FUHGAME_BULLET_DIR must point to a Bullet source checkout")
endif()
file(STRINGS "${BULLET_PHYSICS_SOURCE_DIR}/VERSION" BULLET_VERSION LIMIT_COUNT 1)
set(BUILD_SHARED_LIBS OFF)
set(INSTALL_LIBS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
foreach(module LinearMath BulletCollision BulletDynamics)
    add_subdirectory("${BULLET_PHYSICS_SOURCE_DIR}/src/${module}" "${module}")
    # Project-private libraries, namespaced on installation with the engine.
    set_target_properties(${module} PROPERTIES OUTPUT_NAME "fuhgame_${module}")
    install(TARGETS ${module} EXPORT FuhGameEngineTargets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
endforeach()
set(FUHGAME_BULLET_INCLUDE_DIR "${BULLET_PHYSICS_SOURCE_DIR}/src" PARENT_SCOPE)
# Preserve license + attribution from whichever explicit checkout is used.
install(FILES "${BULLET_PHYSICS_SOURCE_DIR}/LICENSE.txt"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/FuhGameEngine/Bullet")
install(FILES "${BULLET_PHYSICS_SOURCE_DIR}/AUTHORS.txt"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/FuhGameEngine/Bullet")
