# CyVitryx Slang toolchain discovery (offline .slang -> .spv). Never downloads anything.
#
# Search order: CYVITRYX_SLANG_DIR cache var, SLANG_DIR env, VULKAN_SDK env, PATH.
# CyVitryx::Core never needs slangc: it is only used to compile/validate the Slang UI shader library.

set(CYVITRYX_SLANG_DIR "" CACHE PATH "Optional Slang SDK root (containing bin/slangc)")

set(_cyv_slang_hints)
if(CYVITRYX_SLANG_DIR)
    list(APPEND _cyv_slang_hints "${CYVITRYX_SLANG_DIR}/bin" "${CYVITRYX_SLANG_DIR}")
endif()
if(DEFINED ENV{SLANG_DIR} AND NOT "$ENV{SLANG_DIR}" STREQUAL "")
    list(APPEND _cyv_slang_hints "$ENV{SLANG_DIR}/bin" "$ENV{SLANG_DIR}")
endif()
if(DEFINED ENV{VULKAN_SDK} AND NOT "$ENV{VULKAN_SDK}" STREQUAL "")
    list(APPEND _cyv_slang_hints "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin")
endif()

find_program(CYVITRYX_SLANGC_EXECUTABLE NAMES slangc slangc.exe HINTS ${_cyv_slang_hints})

if(CYVITRYX_SLANGC_EXECUTABLE)
    set(CYVITRYX_HAS_SLANGC TRUE)
    message(STATUS "CyVitryx: Found Slang compiler: ${CYVITRYX_SLANGC_EXECUTABLE}")
else()
    set(CYVITRYX_HAS_SLANGC FALSE)
    message(STATUS "CyVitryx: slangc not found (shader SPIR-V validation disabled; set CYVITRYX_SLANG_DIR or SLANG_DIR)")
endif()

set(CYVITRYX_SLANGC_COMMON_ARGS
    -target spirv
    -profile spirv_1_6
    -emit-spirv-directly
    -fvk-use-entrypoint-name
    -fvk-use-scalar-layout
    -matrix-layout-row-major
    -Wno-39001
)

# cyvitryx_compile_slang(SOURCE <file> ENTRY <name> STAGE <stage> OUTPUT <spv>
#                        [INCLUDE_DIRS ...] [DEFINES ...] [CAPABILITIES ...] [DEPENDS ...])
function(cyvitryx_compile_slang)
    cmake_parse_arguments(ARG "" "SOURCE;ENTRY;STAGE;OUTPUT" "INCLUDE_DIRS;DEFINES;CAPABILITIES;DEPENDS" ${ARGN})
    if(NOT CYVITRYX_HAS_SLANGC)
        return()
    endif()
    get_filename_component(_out_dir "${ARG_OUTPUT}" DIRECTORY)
    set(_args "${ARG_SOURCE}" ${CYVITRYX_SLANGC_COMMON_ARGS} -entry "${ARG_ENTRY}" -stage "${ARG_STAGE}")
    foreach(_cap IN LISTS ARG_CAPABILITIES)
        list(APPEND _args -capability "${_cap}")
    endforeach()
    foreach(_inc IN LISTS ARG_INCLUDE_DIRS)
        list(APPEND _args -I "${_inc}")
    endforeach()
    foreach(_def IN LISTS ARG_DEFINES)
        list(APPEND _args -D "${_def}")
    endforeach()
    list(APPEND _args -o "${ARG_OUTPUT}")
    add_custom_command(
        OUTPUT "${ARG_OUTPUT}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_out_dir}"
        COMMAND "${CYVITRYX_SLANGC_EXECUTABLE}" ${_args}
        DEPENDS "${ARG_SOURCE}" ${ARG_DEPENDS}
        COMMENT "slangc ${ARG_ENTRY}:${ARG_STAGE} <- ${ARG_SOURCE}"
        VERBATIM
    )
endfunction()
