cmake_minimum_required(VERSION 3.24)
project(SteamPowerPlantSim VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Link the C/C++ runtime statically on MSVC so the released exe runs without the VC++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(STEAMSIM_BUILD_TESTS "Build unit tests" ON)
option(STEAMSIM_BUILD_GUI   "Build the GUI application (GLFW + Dear ImGui)" ON)

if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8 /fp:fast)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
    add_compile_options(-Wall -Wextra -ffast-math)
endif()

include(cmake/Dependencies.cmake)

# ---------------------------------------------------------------------------
# Core simulation + audio library (no GUI dependency, used by app and tests)
# ---------------------------------------------------------------------------
add_library(steamphysics STATIC
    src/physics/SteamTables.cpp
    src/physics/IF97.cpp
    src/physics/Turbine.cpp
    src/physics/OnceThroughBoiler.cpp
    src/physics/Orifice.cpp
    src/physics/Firebox.cpp
    src/physics/Boiler.cpp
    src/physics/Cylinder.cpp
    src/physics/Mechanics.cpp
    src/physics/Alternator.cpp
    src/physics/ElectricalSystem.cpp
    src/physics/Condenser.cpp
    src/physics/EngineConfig.cpp
    src/physics/Engine.cpp
    src/physics/Bench.cpp
)
target_include_directories(steamphysics PUBLIC src)

add_library(steamcore STATIC
    src/audio/SoundModel.cpp
    src/audio/Simulator.cpp
    src/audio/Scenario.cpp
)
target_link_libraries(steamcore PUBLIC steamphysics)

# ---------------------------------------------------------------------------
# Application
# ---------------------------------------------------------------------------
set(APP_SOURCES
    src/main.cpp
    src/audio/AudioDevice.cpp
    src/audio/miniaudio_impl.c
)
if(STEAMSIM_BUILD_GUI)
    list(APPEND APP_SOURCES
        src/app/App.cpp
        src/app/Ui.cpp
        src/app/Widgets.cpp
        src/app/EngineView.cpp
    )
endif()

add_executable(steamsim ${APP_SOURCES})
target_link_libraries(steamsim PRIVATE steamcore miniaudio_headers)
if(STEAMSIM_BUILD_GUI)
    target_link_libraries(steamsim PRIVATE imgui_glfw_gl3)
    target_compile_definitions(steamsim PRIVATE STEAMSIM_GUI=1)
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(STEAMSIM_BUILD_TESTS)
    enable_testing()
    add_executable(steamtests
        tests/test_main.cpp
        tests/test_steam.cpp
        tests/test_boiler.cpp
        tests/test_engine.cpp
        tests/test_electrical.cpp
        tests/test_boilers.cpp
        tests/test_turbine.cpp
    )
    target_link_libraries(steamtests PRIVATE steamphysics doctest_headers)
    if(MSVC)
        target_compile_options(steamtests PRIVATE /wd5285)
    endif()
    add_test(NAME steamtests COMMAND steamtests)
endif()
