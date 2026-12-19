file(MAKE_DIRECTORY "${OUTPUT}/blocked.log")

function(check_cli expected pattern)
    execute_process(COMMAND "${EXE}" ${ARGN} WORKING_DIRECTORY "${OUTPUT}"
        RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 5)
    if(NOT status STREQUAL "${expected}" OR NOT "${out}${err}" MATCHES "${pattern}")
        message(FATAL_ERROR "Unexpected result ${status} from ${ARGN}\n${out}${err}")
    endif()
endfunction()

check_cli(0 "--fixed-dt" --help)
check_cli(2 "Argument error" --frames 0)
check_cli(2 "Argument error" --fixed-dt NaN)
check_cli(2 "exceeds" --capture 2 out.png --frames 1)
check_cli(1 "Cannot open log" --frames 1 --log blocked.log)
