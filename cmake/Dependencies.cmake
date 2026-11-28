# Third-party dependencies, fetched at configure time.
# Header-only / source-only packages use SOURCE_SUBDIR with a non-existent
# folder so that their own CMakeLists (if any) is NOT executed - we wire the
# targets up ourselves.
include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

# --- miniaudio (audio device I/O, single header) ---------------------------
FetchContent_Declare(miniaudio
    URL https://github.com/mackron/miniaudio/archive/refs/tags/0.11.22.tar.gz
    SOURCE_SUBDIR __none__)
FetchContent_MakeAvailable(miniaudio)
add_library(miniaudio_headers INTERFACE)
target_include_directories(miniaudio_headers SYSTEM INTERFACE ${miniaudio_SOURCE_DIR})

# --- doctest (unit tests, single header) -----------------------------------
if(STEAMSIM_BUILD_TESTS)
    FetchContent_Declare(doctest
        URL https://github.com/doctest/doctest/archive/refs/tags/v2.4.11.tar.gz
        SOURCE_SUBDIR __none__)
    FetchContent_MakeAvailable(doctest)
    add_library(doctest_headers INTERFACE)
    target_include_directories(doctest_headers SYSTEM INTERFACE ${doctest_SOURCE_DIR}/doctest)
endif()

if(STEAMSIM_BUILD_GUI)
    # --- GLFW (window + input) ---------------------------------------------
    set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(glfw
        URL https://github.com/glfw/glfw/archive/refs/tags/3.4.tar.gz)
    FetchContent_MakeAvailable(glfw)

    # --- Dear ImGui ----------------------------------------------------------
    FetchContent_Declare(imgui
        URL https://github.com/ocornut/imgui/archive/refs/tags/v1.91.6.tar.gz
        SOURCE_SUBDIR __none__)
    FetchContent_MakeAvailable(imgui)

    find_package(OpenGL REQUIRED)
    add_library(imgui_glfw_gl3 STATIC
        ${imgui_SOURCE_DIR}/imgui.cpp
        ${imgui_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_SOURCE_DIR}/imgui_tables.cpp
        ${imgui_SOURCE_DIR}/imgui_widgets.cpp
        ${imgui_SOURCE_DIR}/imgui_demo.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
    target_include_directories(imgui_glfw_gl3 SYSTEM PUBLIC
        ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
    target_link_libraries(imgui_glfw_gl3 PUBLIC glfw OpenGL::GL)
    if(MSVC)
        target_compile_options(imgui_glfw_gl3 PRIVATE /W0)
    endif()
endif()
