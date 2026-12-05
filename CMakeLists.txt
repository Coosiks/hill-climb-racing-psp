cmake_minimum_required(VERSION 3.10)
if(POLICY CMP0074)
    cmake_policy(SET CMP0074 NEW)
endif()
project(HillClimbRacing C CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include_directories(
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

add_executable(test_aircontrol
    tools/test_aircontrol.cpp
    src/physics/PhysicsWorld.cpp
    src/physics/Terrain.cpp
    src/physics/PlayerCar.cpp
    src/physics/DriverRig.cpp
    src/graphics/Texture.cpp
    src/graphics/Renderer2D.cpp
    src/core/Config.cpp
    src/core/System.cpp
    src/audio/AudioEngine.cpp
)
target_link_libraries(test_aircontrol box2d ${HCR_SDL2_TARGET} ${OPENGL_LIBRARIES} ${HCR_SYS_LIBS})

add_executable(test_coasting
    tools/test_coasting.cpp
    src/physics/PhysicsWorld.cpp
    src/physics/Terrain.cpp
    src/physics/PlayerCar.cpp
    src/physics/DriverRig.cpp
    src/graphics/Texture.cpp
    src/graphics/Renderer2D.cpp
    src/core/Config.cpp
    src/core/System.cpp
    src/audio/AudioEngine.cpp
)
target_link_libraries(test_coasting box2d ${HCR_SDL2_TARGET} ${OPENGL_LIBRARIES} ${HCR_SYS_LIBS})

add_executable(test_air_sensors
    tools/test_air_sensors.cpp
    src/physics/PhysicsWorld.cpp
    src/physics/Terrain.cpp
    src/physics/PlayerCar.cpp
    src/physics/DriverRig.cpp
    src/graphics/Texture.cpp
    src/graphics/Renderer2D.cpp
    src/core/Config.cpp
    src/core/System.cpp
    src/audio/AudioEngine.cpp
)
target_link_libraries(test_air_sensors box2d ${HCR_SDL2_TARGET} ${OPENGL_LIBRARIES} ${HCR_SYS_LIBS})

add_executable(test_suspension
    tools/test_suspension.cpp
    src/physics/PhysicsWorld.cpp
    src/physics/Terrain.cpp
    src/physics/PlayerCar.cpp
    src/physics/DriverRig.cpp
    src/graphics/Texture.cpp
    src/graphics/Renderer2D.cpp
    src/core/Config.cpp
    src/core/System.cpp
    src/audio/AudioEngine.cpp
)
target_link_libraries(test_suspension box2d ${HCR_SDL2_TARGET} ${OPENGL_LIBRARIES} ${HCR_SYS_LIBS})

add_executable(test_items
    tools/test_items.cpp
    src/physics/PhysicsWorld.cpp
    src/physics/Terrain.cpp
    src/physics/PlayerCar.cpp
    src/physics/DriverRig.cpp
    src/graphics/Texture.cpp
    src/graphics/Renderer2D.cpp
    src/core/Config.cpp
    src/core/System.cpp
    src/audio/AudioEngine.cpp
)
target_link_libraries(test_items box2d ${HCR_SDL2_TARGET} ${OPENGL_LIBRARIES} ${HCR_SYS_LIBS})

add_executable(test_terrain
    tools/test_terrain.cpp
    src/physics/PhysicsWorld.cpp
    src/physics/Terrain.cpp
    src/physics/PlayerCar.cpp
    src/physics/DriverRig.cpp
    src/graphics/Texture.cpp
    src/graphics/Renderer2D.cpp
    src/core/Config.cpp
    src/core/System.cpp
    src/audio/AudioEngine.cpp
)
target_link_libraries(test_terrain box2d ${HCR_SDL2_TARGET} ${OPENGL_LIBRARIES} ${HCR_SYS_LIBS})

add_executable(test_config
    tools/test_config.cpp
    src/physics/PhysicsWorld.cpp
    src/physics/Terrain.cpp
    src/physics/PlayerCar.cpp
    src/physics/DriverRig.cpp
    src/graphics/Texture.cpp
    src/graphics/Renderer2D.cpp
    src/core/Config.cpp
    src/core/System.cpp
    src/audio/AudioEngine.cpp
)
target_link_libraries(test_config box2d ${HCR_SDL2_TARGET} ${OPENGL_LIBRARIES} ${HCR_SYS_LIBS})

add_executable(test_timestep
    tools/test_timestep.cpp
    src/physics/PhysicsWorld.cpp
    src/physics/Terrain.cpp
    src/physics/PlayerCar.cpp
    src/physics/DriverRig.cpp
    src/graphics/Texture.cpp
    src/graphics/Renderer2D.cpp
    src/core/Config.cpp
    src/core/System.cpp
    src/audio/AudioEngine.cpp
)
target_link_libraries(test_timestep box2d ${HCR_SDL2_TARGET} ${OPENGL_LIBRARIES} ${HCR_SYS_LIBS})

add_executable(test_texture
    tools/test_texture.cpp
    src/graphics/Texture.cpp
)
target_link_libraries(test_texture ${HCR_SDL2_TARGET} ${OPENGL_LIBRARIES} ${HCR_SYS_LIBS})

add_executable(test_save
    tools/test_save.cpp
    src/core/PlayerInfo.cpp
)
target_link_libraries(test_save ${HCR_SYS_LIBS})

add_executable(test_garage
    tools/test_garage.cpp
    src/core/Config.cpp
    src/core/PlayerInfo.cpp
    src/core/System.cpp
    src/physics/PhysicsWorld.cpp
    src/physics/Terrain.cpp
    src/physics/PlayerCar.cpp
    src/physics/DriverRig.cpp
    src/graphics/Texture.cpp
    src/graphics/Renderer2D.cpp
    src/audio/AudioEngine.cpp
)
target_link_libraries(test_garage box2d ${HCR_SDL2_TARGET} ${OPENGL_LIBRARIES} ${HCR_SYS_LIBS})

add_executable(test_vehicles
    tools/test_vehicles.cpp
    src/core/Config.cpp
    src/core/PlayerInfo.cpp
    src/core/System.cpp
    src/physics/PhysicsWorld.cpp
    src/physics/Terrain.cpp
    src/physics/PlayerCar.cpp
    src/physics/DriverRig.cpp
    src/graphics/Texture.cpp
    src/graphics/Renderer2D.cpp
    src/audio/AudioEngine.cpp
)
target_link_libraries(test_vehicles box2d ${HCR_SDL2_TARGET} ${OPENGL_LIBRARIES} ${HCR_SYS_LIBS})

add_executable(test_tricks_and_driver
    tools/test_tricks_and_driver.cpp
    src/core/Config.cpp
    src/core/PlayerInfo.cpp
    src/core/System.cpp
    src/physics/PhysicsWorld.cpp
    src/physics/Terrain.cpp
    src/physics/PlayerCar.cpp
    src/physics/DriverRig.cpp
    src/graphics/Texture.cpp
    src/graphics/Renderer2D.cpp
    src/audio/AudioEngine.cpp
)
target_link_libraries(test_tricks_and_driver box2d ${HCR_SDL2_TARGET} ${OPENGL_LIBRARIES} ${HCR_SYS_LIBS})

add_executable(test_audio_and_batch
    tools/test_audio_and_batch.cpp
    src/physics/PlayerCar.cpp
    src/physics/DriverRig.cpp
    src/physics/PhysicsWorld.cpp
    src/physics/Terrain.cpp
    src/core/Config.cpp
    src/core/PlayerInfo.cpp
    src/graphics/Texture.cpp
    src/graphics/Renderer2D.cpp
    src/audio/AudioEngine.cpp
)
target_link_libraries(test_audio_and_batch box2d ${HCR_SDL2_TARGET} ${OPENGL_LIBRARIES} ${HCR_SYS_LIBS})

add_executable(test_stages_and_bridges
    tools/test_stages_and_bridges.cpp
    src/physics/PlayerCar.cpp
    src/physics/DriverRig.cpp
    src/physics/PhysicsWorld.cpp
    src/physics/Terrain.cpp
    src/core/Config.cpp
    src/core/PlayerInfo.cpp
    src/core/System.cpp
    src/graphics/Texture.cpp
    src/graphics/Renderer2D.cpp
    src/audio/AudioEngine.cpp
)
target_link_libraries(test_stages_and_bridges box2d ${HCR_SDL2_TARGET} ${OPENGL_LIBRARIES} ${HCR_SYS_LIBS})

add_executable(test_particles_and_game_stages
    tools/test_particles_and_game_stages.cpp
    src/physics/PlayerCar.cpp
    src/physics/DriverRig.cpp
    src/physics/PhysicsWorld.cpp
    src/physics/Terrain.cpp
    src/core/Config.cpp
    src/core/PlayerInfo.cpp
    src/core/System.cpp
    src/graphics/Texture.cpp
    src/graphics/Renderer2D.cpp
    src/graphics/ParticleSystem.cpp
    src/audio/AudioEngine.cpp
)
target_link_libraries(test_particles_and_game_stages box2d ${HCR_SDL2_TARGET} ${OPENGL_LIBRARIES} ${HCR_SYS_LIBS})

add_executable(test_full_parity_1300
    tools/test_full_parity_1300.cpp
    src/core/Config.cpp
    src/core/PlayerInfo.cpp
    src/core/System.cpp
    src/physics/PhysicsWorld.cpp
    src/physics/Terrain.cpp
    src/physics/PlayerCar.cpp
    src/physics/DriverRig.cpp
    src/graphics/Texture.cpp
    src/graphics/Renderer2D.cpp
    src/graphics/ParticleSystem.cpp
    src/audio/AudioEngine.cpp
)
target_link_libraries(test_full_parity_1300 box2d ${HCR_SDL2_TARGET} ${OPENGL_LIBRARIES} ${HCR_SYS_LIBS})

add_executable(test_audio_pause_bonus
    tools/test_audio_pause_bonus.cpp
    src/core/Config.cpp
    src/core/PlayerInfo.cpp
    src/core/System.cpp
    src/core/Game.cpp
    src/graphics/StageParallax.cpp
    src/physics/PhysicsWorld.cpp
    src/physics/Terrain.cpp
    src/physics/PlayerCar.cpp
    src/physics/DriverRig.cpp
    src/graphics/Texture.cpp
    src/graphics/Font.cpp
    src/graphics/Renderer2D.cpp
    src/graphics/ParticleSystem.cpp
    src/audio/AudioEngine.cpp
)
target_link_libraries(test_audio_pause_bonus box2d ${HCR_SDL2_TARGET} ${OPENGL_LIBRARIES} ${HCR_SYS_LIBS})

add_executable(test_assets_music_ring
    tools/test_assets_music_ring.cpp
    src/core/Config.cpp
    src/core/PlayerInfo.cpp
    src/core/System.cpp
    src/physics/PhysicsWorld.cpp
    src/physics/Terrain.cpp
    src/physics/PlayerCar.cpp
    src/physics/DriverRig.cpp
    src/graphics/Texture.cpp
    src/graphics/Renderer2D.cpp
    src/graphics/ParticleSystem.cpp
    src/audio/AudioEngine.cpp
)
target_link_libraries(test_assets_music_ring box2d ${HCR_SDL2_TARGET} ${OPENGL_LIBRARIES} ${HCR_SYS_LIBS})

add_executable(test_spawn_clearance
    tools/test_spawn_clearance.cpp
    src/core/Game.cpp
    src/graphics/StageParallax.cpp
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
    src/audio/AudioEngine.cpp
)
target_link_libraries(test_spawn_clearance box2d ${HCR_SDL2_TARGET} ${OPENGL_LIBRARIES} ${HCR_SYS_LIBS})

add_executable(test_visual_geometry
    tools/test_visual_geometry.cpp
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
target_link_libraries(test_visual_geometry box2d ${HCR_SDL2_TARGET} ${OPENGL_LIBRARIES} ${HCR_SYS_LIBS})

add_executable(test_psp_budgets
    tools/test_psp_budgets.cpp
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
target_link_libraries(test_psp_budgets box2d ${HCR_SDL2_TARGET} ${OPENGL_LIBRARIES} ${HCR_SYS_LIBS})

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

enable_testing()
foreach(t
    test_aircontrol
    test_coasting
    test_air_sensors
    test_suspension
    test_items
    test_terrain
    test_config
    test_timestep
    test_texture
    test_save
    test_garage
    test_vehicles
    test_tricks_and_driver
    test_audio_and_batch
    test_stages_and_bridges
    test_particles_and_game_stages
    test_full_parity_1300
    test_audio_pause_bonus
    test_assets_music_ring
    test_spawn_clearance
    test_visual_geometry
    test_psp_budgets
)
    add_test(NAME ${t} COMMAND ${t} WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endforeach()

set_tests_properties(
    test_assets_music_ring
    test_visual_geometry
    PROPERTIES LABELS "assets"
)














