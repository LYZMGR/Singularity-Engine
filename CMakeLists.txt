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

add_library(cgltf OBJECT third_party/cgltf/implementation.cpp)
target_include_directories(cgltf SYSTEM PUBLIC third_party/cgltf)
target_compile_definitions(cgltf PRIVATE _CRT_SECURE_NO_WARNINGS)
target_compile_options(cgltf PRIVATE /wd4244 /wd4267)

add_library(singularity STATIC
    engine/src/capture.cpp
    engine/src/diagnostics.cpp
    engine/src/gpu.cpp
    engine/src/model.cpp
    engine/src/pbr.cpp
    engine/src/post.cpp
    engine/src/renderer.cpp
    engine/src/textures.cpp
    engine/src/window.cpp
)
target_include_directories(singularity PUBLIC engine/include)
target_link_libraries(singularity PRIVATE cgltf d3d11 d3dcompiler dxgi windowscodecs ole32 user32)

add_library(sandbox_options STATIC apps/sandbox/options.cpp)
target_include_directories(sandbox_options PUBLIC apps/sandbox)
target_link_libraries(sandbox_options PUBLIC singularity)

function(embed_shader target shader)
    get_filename_component(name "${shader}" NAME_WE)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${shader}")
    file(READ "${shader}" hlsl)
    file(CONFIGURE OUTPUT "generated/${name}_shader.hpp"
        CONTENT "inline constexpr char ${name}Shader[] = R\"hlsl(@hlsl@)hlsl\";\n" @ONLY)
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
endfunction()

embed_shader(singularity engine/shaders/post.hlsl)
embed_shader(singularity engine/shaders/pbr.hlsl)

add_executable(sandbox apps/sandbox/main.cpp apps/sandbox/cube.cpp apps/sandbox/viewer.cpp)
embed_shader(sandbox apps/sandbox/cube.hlsl)
target_compile_definitions(sandbox PRIVATE SINGULARITY_CONFIG="$<CONFIG>")
target_link_libraries(sandbox PRIVATE sandbox_options)

add_executable(make_orbit tools/make_orbit.cpp tools/lens.cpp)
target_link_libraries(make_orbit PRIVATE singularity)
set(orbit "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/assets/orbit.glb")
add_custom_command(OUTPUT "${orbit}" COMMAND make_orbit "${orbit}" DEPENDS make_orbit VERBATIM)
add_custom_target(sandbox_assets DEPENDS "${orbit}")
add_dependencies(sandbox sandbox_assets)

include(CTest)
if(BUILD_TESTING)
    add_executable(core_tests tests/core.cpp)
    target_link_libraries(core_tests PRIVATE sandbox_options)
    add_test(NAME core COMMAND core_tests)
    set(evidence "${CMAKE_CURRENT_BINARY_DIR}/evidence/$<CONFIG>")
    add_test(NAME cli COMMAND "${CMAKE_COMMAND}" "-DEXE=$<TARGET_FILE:sandbox>"
        "-DOUTPUT=${evidence}/cli" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli.cmake")
    add_executable(model_tests tests/model.cpp)
    target_link_libraries(model_tests PRIVATE singularity)
    add_dependencies(model_tests sandbox_assets)
    add_test(NAME model COMMAND model_tests "${evidence}/model" "${orbit}")
    set_tests_properties(core cli model PROPERTIES LABELS core TIMEOUT 15)

    foreach(driver IN ITEMS hardware warp)
        add_test(NAME graphics_${driver} COMMAND powershell.exe -NoProfile -NonInteractive
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/graphics.ps1" -Exe "$<TARGET_FILE:sandbox>"
            -Driver "${driver}" -OutputDir "${evidence}/${driver}" -Config "$<CONFIG>")
        add_test(NAME materials_${driver} COMMAND powershell.exe -NoProfile -NonInteractive
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/materials.ps1" -Exe "$<TARGET_FILE:sandbox>"
            -Driver "${driver}" -OutputDir "${evidence}/${driver}/materials" -Config "$<CONFIG>")
        set_tests_properties(graphics_${driver} materials_${driver} PROPERTIES
            LABELS "graphics;${driver}" RUN_SERIAL TRUE TIMEOUT 90)
    endforeach()
endif()
