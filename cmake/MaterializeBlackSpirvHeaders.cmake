# Convert the checked-in SPIR-V bytes to endian-correct C++ word arrays without
# Python, a shader compiler, source-tree writes, or network access.
if(NOT DEFINED SHADERS OR NOT DEFINED OUTPUT_DIR)
    message(FATAL_ERROR "SHADERS and OUTPUT_DIR are required")
endif()
file(GLOB _modules "${SHADERS}/*.spv")
if(NOT _modules)
    message(FATAL_ERROR "No canonical SPIR-V inputs")
endif()
file(MAKE_DIRECTORY "${OUTPUT_DIR}")
foreach(_module IN LISTS _modules)
    get_filename_component(_stem "${_module}" NAME_WE)
    if(_stem STREQUAL "black_horizon_lit")
        set(_stem black_horizon_lit_frag)
    endif()
    set(_header "${OUTPUT_DIR}/${_stem}.h")
    file(READ "${_module}" _hex HEX)
    string(LENGTH "${_hex}" _length)
    math(EXPR _tail "${_length} % 8")
    if(_length LESS 40 OR NOT _tail EQUAL 0 OR NOT _hex MATCHES "^03022307")
        message(FATAL_ERROR "Invalid SPIR-V input: ${_module}")
    endif()
    # SPIR-V files contain little-endian uint32 words. Reverse the four bytes.
    string(REGEX REPLACE "(..)(..)(..)(..)" "0x\\4\\3\\2\\1," _words "${_hex}")
    string(REGEX REPLACE "(0x........,0x........,0x........,0x........,)" "\\1\n" _lines "${_words}")
    if(NOT _lines MATCHES "\n$")
        string(APPEND _lines "\n")
    endif()
    set(_content "{\n${_lines}}\n")
    # Preserve the canonical Git blob format on every host and avoid timestamp
    # churn for byte-identical generated outputs.
    file(CONFIGURE OUTPUT "${_header}" CONTENT "${_content}" @ONLY NEWLINE_STYLE LF)
    # The native custom command groups all generated outputs into one rule.
    # After an actual dependency change, refresh all output timestamps so
    # MSBuild doesn't regenerate an unchanged array on every later build.
    # Standalone checks omit this option and preserve unchanged timestamps.
    if(TOUCH_OUTPUTS)
        file(TOUCH_NOCREATE "${_header}")
    endif()
endforeach()
