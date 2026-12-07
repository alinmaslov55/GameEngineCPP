file(GLOB_RECURSE TEST_SOURCES CONFIGURE_DEPENDS
    "src/*.cpp"
)

add_executable(EngineTests ${TEST_SOURCES})

# Apply strict compiler warnings
target_compile_options(EngineTests PRIVATE ${ENGINE_COMPILER_WARNINGS})

target_include_directories(EngineTests PRIVATE
    "${CMAKE_SOURCE_DIR}/Sandbox/src"
    ${Stb_INCLUDE_DIR}
)

target_link_libraries(EngineTests PRIVATE
    Engine
    SandboxGameplay
    GTest::gtest
    GTest::gtest_main
)
target_precompile_headers(EngineTests REUSE_FROM Engine)

add_test(NAME EngineTests COMMAND EngineTests)
set_tests_properties(EngineTests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")


