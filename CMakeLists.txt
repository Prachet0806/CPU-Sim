cmake_minimum_required(VERSION 3.15)
project(cpu_sim VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Build options
option(BUILD_TESTS "Build unit tests" ON)
option(BUILD_FUZZER "Build the config parser libFuzzer target" OFF)

# Interface target for strict warnings (applied only to project targets, not dependencies)
add_library(project_warnings INTERFACE)
target_compile_options(project_warnings INTERFACE
    $<$<CXX_COMPILER_ID:GNU,Clang>:
        -Wall
        -Wextra
        -Wpedantic
        -Werror
        -Wshadow
        -Wnon-virtual-dtor
        -Wold-style-cast
        -Wcast-align
        -Wunused
        -Woverloaded-virtual
        -Wconversion
        -Wsign-conversion
        -Wnull-dereference
        -Wdouble-promotion
    >
    $<$<CXX_COMPILER_ID:MSVC>:
        /W4
        /WX
        /permissive-
    >
)

# Include directories
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include)

# Source files
set(SIM_SOURCES
    src/main.cpp
    src/config/Cli.cpp
    src/config/ConfigJson.cpp
    src/config/BranchOptions.cpp
    src/arch/Pipeline.cpp
    src/arch/Cache.cpp
    src/arch/BranchPredictor.cpp
    src/sim/Simulator.cpp
    src/workload/MatMulWorkload.cpp
    src/workload/Conv1DWorkload.cpp
    src/workload/BranchWorkload.cpp
)

# Main executable
add_executable(cpu-sim ${SIM_SOURCES})
target_compile_features(cpu-sim PRIVATE cxx_std_17)
target_link_libraries(cpu-sim PRIVATE project_warnings)
set_target_properties(cpu-sim PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
)

# Unit tests
if(BUILD_TESTS)
    enable_testing()
    add_executable(unit_tests
        src/test_main.cpp
        src/arch/Pipeline.cpp
        src/arch/Cache.cpp
        src/arch/BranchPredictor.cpp
        src/sim/Simulator.cpp
        src/workload/MatMulWorkload.cpp
        src/workload/Conv1DWorkload.cpp
        src/workload/BranchWorkload.cpp
    )
    target_compile_features(unit_tests PRIVATE cxx_std_17)
    target_link_libraries(unit_tests PRIVATE project_warnings)
    
    add_test(NAME unit_tests COMMAND unit_tests)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_executable(cache_trace_test tests/cache_trace.cpp src/arch/Cache.cpp)
    target_link_libraries(cache_trace_test PRIVATE project_warnings)
    add_test(NAME cache_differential
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/cache_differential.py
                $<TARGET_FILE:cache_trace_test>)
    
    add_test(NAME integration_matmul_32kb
        COMMAND cpu-sim --workload matmul --matmul-n 2 --cache-size 32768 --json)
    set_tests_properties(integration_matmul_32kb PROPERTIES
        PASS_REGULAR_EXPRESSION "\"instructions_retired\": 32")
    add_test(NAME integration_branch
        COMMAND cpu-sim --workload branch --branch-count 3 --bp-accuracy 0 --json)
    set_tests_properties(integration_branch PROPERTIES
        PASS_REGULAR_EXPRESSION "\"instructions_retired\": 6")
    add_test(NAME integration_branch_flush
        COMMAND cpu-sim --workload branch --branch-count 8 --branch-pattern alternating
                        --bp-predictor static --front-end-flush --json)
    set_tests_properties(integration_branch_flush PROPERTIES
        PASS_REGULAR_EXPRESSION "\"ipc_model\": \"with_front_end_flush\"")
    add_test(NAME integration_config
        COMMAND cpu-sim --config ${CMAKE_CURRENT_SOURCE_DIR}/src/config/tests/conv1d_config.json)
    set_tests_properties(integration_config PROPERTIES
        PASS_REGULAR_EXPRESSION "\"instructions_retired\": 24")
    add_test(NAME integration_escaped_config
        COMMAND cpu-sim --config ${CMAKE_CURRENT_SOURCE_DIR}/src/config/tests/config_escaped_valid.json)
    set_tests_properties(integration_escaped_config PROPERTIES
        PASS_REGULAR_EXPRESSION "\"instructions_retired\": 32")
    add_test(NAME integration_instruction_budget
        COMMAND cpu-sim --workload matmul --matmul-n 2 --max-instructions 3 --json)
    set_tests_properties(integration_instruction_budget PROPERTIES
        PASS_REGULAR_EXPRESSION "\"truncated\": true")
    add_test(NAME integration_budget_config
        COMMAND cpu-sim --config ${CMAKE_CURRENT_SOURCE_DIR}/src/config/tests/config_budget.json)
    set_tests_properties(integration_budget_config PROPERTIES
        PASS_REGULAR_EXPRESSION "\"truncated\": true")
    foreach(case bad_escape bad_surrogate truncated duplicate)
        add_test(NAME reject_config_${case}
            COMMAND ${CMAKE_COMMAND}
                -DCPU_SIM_EXE=$<TARGET_FILE:cpu-sim>
                -DTEST_CONFIG_PATH=${CMAKE_CURRENT_SOURCE_DIR}/src/config/tests/config_${case}.json
                -P ${CMAKE_CURRENT_SOURCE_DIR}/src/config/tests/check_rejected_config.cmake)
    endforeach()
    add_test(NAME reject_pipeline_cycle_limit
        COMMAND ${CMAKE_COMMAND}
            -DCPU_SIM_EXE=$<TARGET_FILE:cpu-sim>
            -DTEST_CONFIG_PATH=${CMAKE_CURRENT_SOURCE_DIR}/src/config/tests/config_pipeline_cycle_limit.json
            -P ${CMAKE_CURRENT_SOURCE_DIR}/src/config/tests/check_pipeline_cycle_limit.cmake)
    add_test(NAME reject_large_config
        COMMAND ${CMAKE_COMMAND}
            -DCPU_SIM_EXE=$<TARGET_FILE:cpu-sim>
            -DTEST_CONFIG_PATH=${CMAKE_CURRENT_BINARY_DIR}/large_config.json
            -P ${CMAKE_CURRENT_SOURCE_DIR}/src/config/tests/reject_large_config.cmake)
    add_test(NAME unicode_config_cases
        COMMAND ${CMAKE_COMMAND}
            -DCPU_SIM_EXE=$<TARGET_FILE:cpu-sim>
            -DTEST_CONFIG_PATH=${CMAKE_CURRENT_BINARY_DIR}/unicode_config.json
            -P ${CMAKE_CURRENT_SOURCE_DIR}/src/config/tests/check_unicode_config.cmake)
    add_test(NAME reject_invalid_config
        COMMAND cpu-sim --config ${CMAKE_CURRENT_SOURCE_DIR}/src/config/tests/invalid_config.json)
    set_tests_properties(reject_invalid_config PROPERTIES WILL_FAIL TRUE)
    add_test(NAME reject_width_nine COMMAND cpu-sim --issue-width 9)
    set_tests_properties(reject_width_nine PROPERTIES WILL_FAIL TRUE)
    add_test(NAME reject_nan_accuracy COMMAND cpu-sim --bp-accuracy nan)
    set_tests_properties(reject_nan_accuracy PROPERTIES WILL_FAIL TRUE)
    add_test(NAME reject_conv_kernel COMMAND cpu-sim --workload conv1d --conv1d-len 3 --conv1d-kernel 4)
    set_tests_properties(reject_conv_kernel PROPERTIES WILL_FAIL TRUE)
    add_test(NAME reject_zero_progress COMMAND cpu-sim --progress --progress-interval 0)
    set_tests_properties(reject_zero_progress PROPERTIES WILL_FAIL TRUE)
    add_test(NAME reject_negative_budget COMMAND cpu-sim --max-instructions -1)
    set_tests_properties(reject_negative_budget PROPERTIES WILL_FAIL TRUE)
    add_test(NAME reject_overflowing_cache_geometry
        COMMAND cpu-sim --cache-size 128 --cache-line-size 2147483648 --cache-assoc 2)
    set_tests_properties(reject_overflowing_cache_geometry PROPERTIES WILL_FAIL TRUE)
endif()

if(BUILD_FUZZER)
    add_executable(config_fuzzer src/config/fuzz_config.cpp src/config/ConfigJson.cpp src/config/BranchOptions.cpp)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
        target_compile_options(config_fuzzer PRIVATE /fsanitize=fuzzer /fsanitize=address /Zi)
        target_link_options(config_fuzzer PRIVATE /DEBUG /INCREMENTAL:NO)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(Clang|AppleClang)$" AND NOT MSVC)
        target_compile_options(config_fuzzer PRIVATE -fsanitize=fuzzer,address,undefined -fno-omit-frame-pointer -g)
        target_link_options(config_fuzzer PRIVATE -fsanitize=fuzzer,address,undefined)
    else()
        message(FATAL_ERROR "BUILD_FUZZER requires MSVC or Clang with libFuzzer and the GNU-style driver")
    endif()
endif()

# Installation
install(TARGETS cpu-sim
    RUNTIME DESTINATION bin
)

# Package configuration
include(CPack)
set(CPACK_PROJECT_NAME ${PROJECT_NAME})
set(CPACK_PROJECT_VERSION ${PROJECT_VERSION})
set(CPACK_GENERATOR "ZIP")
