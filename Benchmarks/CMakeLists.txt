add_executable(EngineBenchmarks
    "src/MainBenchmarks.cpp"
)

target_compile_options(EngineBenchmarks PRIVATE ${ENGINE_COMPILER_WARNINGS})

target_include_directories(EngineBenchmarks PRIVATE
    "${CMAKE_SOURCE_DIR}/Sandbox/src"
    ${Stb_INCLUDE_DIR}
)

target_link_libraries(EngineBenchmarks PRIVATE
    Engine
    SandboxGameplay
)
target_precompile_headers(EngineBenchmarks REUSE_FROM Engine)

set_target_properties(EngineBenchmarks PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
)
