cmake_minimum_required(VERSION 3.24)
project(SingularityEngine LANGUAGES CXX)

if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_CXX_COMPILER_ARCHITECTURE_ID STREQUAL "x64")
    message(FATAL_ERROR "Singularity Engine requires Windows and MSVC x64. Configure with -A x64.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(/W4 /permissive- /utf-8 /EHsc)
add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00)

add_library(singularity STATIC
    engine/src/capture.cpp
    engine/src/diagnostics.cpp
    engine/src/renderer.cpp
    engine/src/window.cpp
)
target_include_directories(singularity PUBLIC engine/include)
target_link_libraries(singularity PRIVATE d3d11 dxgi windowscodecs ole32 user32)

add_library(sandbox_options STATIC apps/sandbox/options.cpp)
target_include_directories(sandbox_options PUBLIC apps/sandbox)
target_link_libraries(sandbox_options PUBLIC singularity)

# Keep the sandbox executable self-contained, with editable HLSL tracked by CMake.
set(shader apps/sandbox/cube.hlsl)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${shader}")
file(READ "${shader}" hlsl)
file(CONFIGURE OUTPUT generated/cube_shader.hpp
    CONTENT "inline constexpr char cubeShader[] = R\"hlsl(@hlsl@)hlsl\";\n" @ONLY)
add_executable(sandbox apps/sandbox/main.cpp apps/sandbox/cube.cpp)
target_include_directories(sandbox PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_definitions(sandbox PRIVATE SINGULARITY_CONFIG="$<CONFIG>")
target_link_libraries(sandbox PRIVATE sandbox_options d3dcompiler)

include(CTest)
if(BUILD_TESTING)
    add_executable(core_tests tests/core.cpp)
    target_link_libraries(core_tests PRIVATE sandbox_options)
    add_test(NAME core COMMAND core_tests)
    set_tests_properties(core PROPERTIES LABELS core TIMEOUT 10)
endif()
