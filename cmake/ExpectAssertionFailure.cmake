# P03: run the assertion death test and require both a nonzero exit and the
# fatal message. CTest's WILL_FAIL treats an abort as an exception rather than
# an invertible failure, so this wrapper performs the check explicitly.
if(NOT DEFINED TEST_EXECUTABLE)
    message(FATAL_ERROR "TEST_EXECUTABLE is required")
endif()

execute_process(
    COMMAND "${TEST_EXECUTABLE}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE stdout
    ERROR_VARIABLE stderr)

set(output "${stdout}${stderr}")
if(result EQUAL 0)
    message(FATAL_ERROR "Assertion death test exited 0; expected a fatal abort")
endif()

if(NOT output MATCHES "Assertion failed|Verification failed")
    message(FATAL_ERROR "Assertion death test did not emit the expected fatal message:\n${output}")
endif()

message(STATUS "Assertion death test passed (nonzero exit and fatal message).")
