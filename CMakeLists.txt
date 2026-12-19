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
    engine/src/diagnostics.cpp
)
target_include_directories(singularity PUBLIC engine/include)

add_library(sandbox_options STATIC apps/sandbox/options.cpp)
target_include_directories(sandbox_options PUBLIC apps/sandbox)
target_link_libraries(sandbox_options PUBLIC singularity)

include(CTest)
if(BUILD_TESTING)
    add_executable(core_tests tests/core.cpp)
    target_link_libraries(core_tests PRIVATE sandbox_options)
    add_test(NAME core COMMAND core_tests)
    set_tests_properties(core PROPERTIES LABELS core TIMEOUT 10)
endif()
