set(valid_surrogate "\\uD83D\\uDE00")
file(WRITE "${TEST_CONFIG_PATH}" "{\"${valid_surrogate}\":1}")
execute_process(COMMAND "${CPU_SIM_EXE}" --config "${TEST_CONFIG_PATH}"
                RESULT_VARIABLE result ERROR_VARIABLE error)
if(result EQUAL 0 OR NOT error MATCHES "Invalid or unknown config field")
    message(FATAL_ERROR "Valid surrogate pair was not parsed: ${result} ${error}")
endif()

string(ASCII 192 175 invalid_utf8)
file(WRITE "${TEST_CONFIG_PATH}" "{\"workload\":\"${invalid_utf8}\"}")
execute_process(COMMAND "${CPU_SIM_EXE}" --config "${TEST_CONFIG_PATH}"
                RESULT_VARIABLE result ERROR_VARIABLE error)
file(REMOVE "${TEST_CONFIG_PATH}")
if(result EQUAL 0 OR NOT error MATCHES "Invalid flat JSON configuration")
    message(FATAL_ERROR "Malformed UTF-8 was not rejected by the parser: ${result} ${error}")
endif()
