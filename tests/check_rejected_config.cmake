execute_process(COMMAND "${CPU_SIM_EXE}" --config "${TEST_CONFIG_PATH}"
                RESULT_VARIABLE result ERROR_VARIABLE error OUTPUT_VARIABLE output)
if(NOT "${result}" STREQUAL "1" OR NOT error MATCHES "^Error: Invalid flat JSON configuration")
    message(FATAL_ERROR "Expected a parser rejection for ${TEST_CONFIG_PATH}: ${result} ${error} ${output}")
endif()
