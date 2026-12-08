execute_process(
    COMMAND "${CPU_SIM_EXE}" --workload matmul --matmul-n 1 --max-instructions 1
            --cache-miss-latency 4294967295 --max-pipeline-cycles 8 --json
    RESULT_VARIABLE cli_result ERROR_VARIABLE cli_error OUTPUT_VARIABLE cli_output TIMEOUT 5)
if(NOT "${cli_result}" STREQUAL "1" OR
   NOT cli_error MATCHES "^Error: Pipeline cycle limit reached before simulation completed" OR
   NOT cli_output STREQUAL "")
    message(FATAL_ERROR "CLI cycle limit failed: ${cli_result} ${cli_error} ${cli_output}")
endif()

execute_process(COMMAND "${CPU_SIM_EXE}" --config "${TEST_CONFIG_PATH}"
                RESULT_VARIABLE config_result ERROR_VARIABLE config_error OUTPUT_VARIABLE config_output TIMEOUT 5)
if(NOT "${config_result}" STREQUAL "1" OR
   NOT config_error MATCHES "^Error: Pipeline cycle limit reached before simulation completed" OR
   NOT config_output STREQUAL "")
    message(FATAL_ERROR "Config cycle limit failed: ${config_result} ${config_error} ${config_output}")
endif()
