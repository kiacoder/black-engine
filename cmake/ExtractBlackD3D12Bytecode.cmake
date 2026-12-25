# Materialize only the two known members from the tracked generated archive.
# Do not extract arbitrary archive paths or introduce a native Python dependency.
if(NOT DEFINED ARCHIVE OR NOT DEFINED DESTINATION)
    message(FATAL_ERROR "ARCHIVE and DESTINATION are required")
endif()
set(_name black_d3d12_builtin_bytecode.h)
set(_header "${DESTINATION}/${_name}")
set(_digest "${_header}.sha256")
file(REMOVE "${_header}" "${_digest}")
# A child extraction process lets us clean up a partially extracted header
# even when the archive reader itself reports a malformed or missing member.
execute_process(COMMAND "${CMAKE_COMMAND}" -E tar xf "${ARCHIVE}" "${_name}" "${_name}.sha256"
                WORKING_DIRECTORY "${DESTINATION}"
                RESULT_VARIABLE _extracted ERROR_VARIABLE _archive_error)
if(NOT _extracted EQUAL 0 OR NOT EXISTS "${_header}" OR NOT EXISTS "${_digest}")
    file(REMOVE "${_header}" "${_digest}")
    message(FATAL_ERROR "Offline D3D12 archive lacks required members")
endif()
file(READ "${_digest}" _expected)
string(STRIP "${_expected}" _expected)
file(SHA256 "${_header}" _actual)
if(NOT _actual STREQUAL _expected)
    file(REMOVE "${_header}" "${_digest}")
    message(FATAL_ERROR "Offline D3D12 header SHA-256 mismatch")
endif()
