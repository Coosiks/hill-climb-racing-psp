cmake_minimum_required(VERSION 3.10)
if(POLICY CMP0074)
    cmake_policy(SET CMP0074 NEW)
endif()
project(HillClimbRacing C CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include_directories(
    ${CMAKE_SOURCE_DIR}
    src
    vendor
    vendor/Box2D
    vendor/stb
)

file(GLOB_RECURSE BOX2D_SOURCES "vendor/Box2D/Box2D/*.cpp")

add_library(box2d STATIC ${BOX2D_SOURCES})

set(HCR_SOURCES
    src/main.cpp
    src/core/System.cpp
    src/core/Config.cpp
    src/core/PlayerInfo.cpp
    src/core/Game.cpp
    src/graphics/StageParallax.cpp
    src/graphics/Texture.cpp
    src/graphics/Font.cpp
    src/graphics/Renderer2D.cpp
    src/graphics/ParticleSystem.cpp
    src/physics/PhysicsWorld.cpp
    src/physics/Terrain.cpp
    src/physics/PlayerCar.cpp
    src/physics/DriverRig.cpp
    src/audio/AudioEngine.cpp
)

if(WIN32)
    add_compile_definitions(SDL_MAIN_HANDLED NOMINMAX _CRT_SECURE_NO_WARNINGS)
endif()

find_package(SDL2 REQUIRED)
find_package(OpenGL REQUIRED)

if(TARGET SDL2::SDL2)
    set(HCR_SDL2_TARGET SDL2::SDL2)
    get_target_property(HCR_SDL2_INC SDL2::SDL2 INTERFACE_INCLUDE_DIRECTORIES)
    if(HCR_SDL2_INC)
        include_directories(${HCR_SDL2_INC})
    endif()
else()
    set(HCR_SDL2_TARGET ${SDL2_LIBRARIES})
    include_directories(${SDL2_INCLUDE_DIRS})
endif()

if(OPENGL_INCLUDE_DIR)
    include_directories(${OPENGL_INCLUDE_DIR})
endif()

set(HCR_SYS_LIBS "")
if(UNIX)
    list(APPEND HCR_SYS_LIBS m pthread)
endif()

add_executable(hcr_pc ${HCR_SOURCES})
execute_process(COMMAND git rev-parse HEAD
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    OUTPUT_VARIABLE GIT_SHA OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT GIT_SHA)
    set(GIT_SHA "unknown")
endif()
target_link_libraries(hcr_pc box2d ${HCR_SDL2_TARGET} ${OPENGL_LIBRARIES} ${HCR_SYS_LIBS})
target_compile_definitions(hcr_pc PRIVATE NDEBUG GIT_SHA="${GIT_SHA}")

add_executable(render_snapshots
    tools/render_snapshots.cpp
    src/core/Config.cpp
    src/core/PlayerInfo.cpp
    src/physics/PhysicsWorld.cpp
    src/physics/Terrain.cpp
    src/physics/PlayerCar.cpp
    src/physics/DriverRig.cpp
    src/graphics/Texture.cpp
    src/graphics/Renderer2D.cpp
    src/graphics/StageParallax.cpp
)
target_compile_definitions(render_snapshots PRIVATE HCR_HEADLESS_SNAPSHOT)
target_link_libraries(render_snapshots box2d ${HCR_SYS_LIBS})

set(PARITY_TEST_SOURCES
    src/core/Game.cpp
    src/core/Config.cpp
    src/core/PlayerInfo.cpp
    src/core/System.cpp
    src/physics/PhysicsWorld.cpp
    src/physics/Terrain.cpp
    src/physics/PlayerCar.cpp
    src/physics/DriverRig.cpp
    src/graphics/Texture.cpp
    src/graphics/Font.cpp
    src/graphics/Renderer2D.cpp
    src/graphics/ParticleSystem.cpp
    src/graphics/StageParallax.cpp
    src/audio/AudioEngine.cpp
)

foreach(pt
    test_1to1_static_contract
    test_1to1_driver_skeleton
    test_1to1_physics_dynamics
    test_1to1_visual_geometry
    test_platform_budgets_and_save
    test_1to1_assets
)
    add_executable(${pt} tools/parity/${pt}.cpp ${PARITY_TEST_SOURCES})
    target_link_libraries(${pt} box2d ${HCR_SDL2_TARGET} ${OPENGL_LIBRARIES} ${HCR_SYS_LIBS})
endforeach()

enable_testing()
foreach(t
    test_1to1_static_contract
    test_1to1_driver_skeleton
    test_1to1_physics_dynamics
    test_1to1_visual_geometry
    test_platform_budgets_and_save
    test_1to1_assets
)
    add_test(NAME ${t} COMMAND ${t} WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endforeach()

set_tests_properties(
    test_1to1_assets
    PROPERTIES LABELS "assets"
)














