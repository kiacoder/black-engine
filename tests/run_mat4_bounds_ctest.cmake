# Check both public accessors in child processes. Bounds failures are required
# to abort with an explicit diagnostic even in release/exception-free builds.
if(NOT DEFINED TEST_EXE OR TEST_EXE STREQUAL "")
  message(FATAL_ERROR "TEST_EXE is required")
endif()
# 32-bit int on every supported Windows, Linux and emscripten target.
set(coords
  "-1,0" "0,-1" "4,0" "0,4"
  "1,-1" "4,-4" "0,16" "3,4"
  "-2147483648,0" "0,-2147483648"
  "2147483647,0" "0,2147483647"
  "2147483647,2147483647" "-2147483648,-2147483648"
)
set(count 0)
foreach(mode IN ITEMS mutable const)
  foreach(coord IN LISTS coords)
    string(REPLACE "," ";" pair "${coord}")
    list(GET pair 0 row)
    list(GET pair 1 column)
    execute_process(
      COMMAND "${TEST_EXE}" --invalid-matrix-access "${row}" "${column}" "${mode}"
      RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 5
    )
    set(expected "BlackMath Mat4::at: index out of bounds (row=${row}, column=${column})")
    string(FIND "${err}" "${expected}" pos)
    if(result STREQUAL "0" OR result MATCHES "[Tt]imeout" OR pos EQUAL -1)
      message(FATAL_ERROR "Mat4 ${mode} (${coord}) did not fail fast: ${result}\n${out}\n${err}")
    endif()
    math(EXPR count "${count}+1")
  endforeach()
endforeach()
message(STATUS "All ${count} invalid Mat4 accesses were refused before indexing")
