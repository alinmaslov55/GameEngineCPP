cmake_minimum_required(VERSION 3.20)
if(POLICY CMP0141)
    cmake_policy(SET CMP0141 NEW)
    # Use /Z7 embedded debug info so MSVC REUSE_FROM PCH never corrupts shared PDBs on incremental Debug builds
    set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>")
endif()
project(IsometricEngine VERSION 0.1.0 LANGUAGES CXX)

# C++20
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Enable Link-Time Optimization (IPO/LTO) for Release builds
include(CheckIPOSupported)
check_ipo_supported(RESULT ipo_supported)
if(ipo_supported)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
endif()

# SIMD Intrinsics and Math optimizations
if(MSVC)
    add_compile_options(/utf-8 /permissive- /Zc:__cplusplus)
    add_compile_options($<$<CONFIG:Release>:/arch:AVX2>)
endif()
add_compile_definitions(GLM_FORCE_INTRINSICS)
add_compile_definitions(_CRT_SECURE_NO_WARNINGS)

# Strict Compiler Warnings Configuration
if(MSVC)
    set(ENGINE_COMPILER_WARNINGS
        /W4
        /wd4100 # unreferenced formal parameter (callback signatures and debug-only log parameters)
        /wd4324 # structure was padded due to alignment specifier (intentional alignas(64) cache-line alignment)
        /external:anglebrackets
        /external:W0
    )
else()
    set(ENGINE_COMPILER_WARNINGS
        -Wall
        -Wextra
        -Wpedantic
        -Wno-unused-parameter
    )
endif()

# Build Configuration Options
option(ENGINE_BUILD_EDITOR "Build the ImGui Editor UI" ON)
option(ENGINE_BUILD_TESTS "Build the GTest unit test suite" ON)
option(ENGINE_BUILD_BENCHMARKS "Build the performance benchmark suite" ON)

# Finding Installed Packages
find_package(SDL3 CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
if(ENGINE_BUILD_EDITOR)
    find_package(imgui CONFIG REQUIRED)
endif()
find_package(box2d CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(glad CONFIG REQUIRED)
find_package(Stb REQUIRED)
if(ENGINE_BUILD_TESTS)
    find_package(GTest CONFIG REQUIRED)
    enable_testing()
endif()

# Sub-Projects
add_subdirectory(Engine)
add_subdirectory(Sandbox)
if(ENGINE_BUILD_TESTS)
    add_subdirectory(Tests)
endif()
if(ENGINE_BUILD_BENCHMARKS)
    add_subdirectory(Benchmarks)
endif()

