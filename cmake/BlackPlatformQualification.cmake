# A requested native graphics build must not silently become CPU research.
# Standalone WSI probes and the CPU subset remain available without this flag.
function(black_validate_native_graphics windows cpu_only require_native)
    if(require_native AND (NOT windows OR cpu_only))
        message(FATAL_ERROR "Native graphics is unsupported for the requested platform/configuration. Linux supports CPU/headless and separate WSI probes only in this preview; a qualified native graphics application requires Windows and BLACK_ENGINE_CPU_ONLY=OFF.")
    endif()
endfunction()
