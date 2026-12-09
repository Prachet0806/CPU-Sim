string(REPEAT " " 1048577 padding)
file(WRITE "${TEST_CONFIG_PATH}" "{\"workload\":\"matmul\"}${padding}")
execute_process(COMMAND "${CPU_SIM_EXE}" --config "${TEST_CONFIG_PATH}"
                RESULT_VARIABLE result ERROR_VARIABLE error)
file(REMOVE "${TEST_CONFIG_PATH}")
if(result EQUAL 0 OR NOT error MATCHES "exceeds 1 MiB")
    message(FATAL_ERROR "Oversized config was not rejected: ${result} ${error}")
endif()
