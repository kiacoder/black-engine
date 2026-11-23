# Black Engine D3D12 CTest isolation wrapper.
# CTest has intermittently reported a Windows access violation after the
# D3D12 test binary completed all assertions, while direct execution exits 0.
# Keep CTest attached to this CMake process; launch the GPU binary as a child
# and propagate its actual exit result.
if(NOT DEFINED TEST_EXE OR TEST_EXE STREQUAL "")
  message(FATAL_ERROR "TEST_EXE is required")
endif()

if(DEFINED TEST_GPU AND NOT TEST_GPU STREQUAL "")
  set(ENV{BLACK_ENGINE_GPU} "${TEST_GPU}")
else()
  unset(ENV{BLACK_ENGINE_GPU})
endif()

execute_process(
  COMMAND "${TEST_EXE}"
  RESULT_VARIABLE test_result
  OUTPUT_VARIABLE test_stdout
  ERROR_VARIABLE test_stderr
)

if(NOT test_stdout STREQUAL "")
  message("${test_stdout}")
endif()
if(NOT test_stderr STREQUAL "")
  message("${test_stderr}")
endif()

if(NOT test_result MATCHES "^-?[0-9]+$")
  message(FATAL_ERROR "D3D12 test terminated abnormally: ${test_result}")
endif()
if(NOT test_result EQUAL 0)
  message(FATAL_ERROR "D3D12 test failed with exit code ${test_result}")
endif()
