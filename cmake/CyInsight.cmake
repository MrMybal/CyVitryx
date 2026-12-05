# Private instrumentation for CyVitryx implementation targets only.
option(CYVITRYX_TRACE "Instrument CyVitryx with the application-owned CyInsightLib runtime" OFF)
# OFF by default: configuring never touches the network unless explicitly requested.
option(CYVITRYX_TRACE_FETCH "Fetch pinned CyInsightLib when tracing has no provided/installed runtime" OFF)

set(CYVITRYX_TRACE_SHARED_RUNTIME OFF)
set(CYVITRYX_TRACE_RUNTIME_FETCHED OFF)
if(CYVITRYX_TRACE)
    if(NOT TARGET CyInsightLib::CyInsightLib)
        find_package(CyInsightLib 0.1.1 CONFIG QUIET)
    endif()
    if(NOT TARGET CyInsightLib::CyInsightLib AND CYVITRYX_TRACE_FETCH)
        include(FetchContent)
        FetchContent_Declare(CyInsightLib
            GIT_REPOSITORY https://github.com/MrMybal/CyInsightLib.git
            GIT_TAG bc844721f2c1be0d037cc506be4f7d0d921329a4 # v0.1.1
            GIT_SUBMODULES "")
        function(cyvitryx_provide_trace_runtime)
            set(BUILD_SHARED_LIBS ON)
            set(CYINSIGHTLIB_ENABLED ON)
            set(CYINSIGHTLIB_BUILD_TESTS OFF)
            set(CYINSIGHTLIB_BUILD_EXAMPLE OFF)
            set(CYINSIGHTLIB_BUILD_BENCHMARK OFF)
            set(CYINSIGHTLIB_INSTALL OFF)
            FetchContent_MakeAvailable(CyInsightLib)
        endfunction()
        cyvitryx_provide_trace_runtime()
        set(CYVITRYX_TRACE_RUNTIME_FETCHED ON)
    endif()
    if(NOT TARGET CyInsightLib::CyInsightLib)
        message(FATAL_ERROR "CYVITRYX_TRACE requires CyInsightLib::CyInsightLib. Provide the common target, install CyInsightLib 0.1.1, or enable CYVITRYX_TRACE_FETCH (network download, build-tree only: such a build cannot be installed).")
    endif()
    get_target_property(_cyv_trace_runtime_type CyInsightLib::CyInsightLib TYPE)
    if(_cyv_trace_runtime_type STREQUAL "SHARED_LIBRARY")
        set(CYVITRYX_TRACE_SHARED_RUNTIME ON)
    endif()
    if(CYVITRYX_TRACE_RUNTIME_FETCHED)
        # The fetched runtime is built with CYINSIGHTLIB_INSTALL=OFF: an installed CyVitryx package would
        # declare find_dependency(CyInsightLib) on a library that is not installed anywhere. Build-tree use
        # stays fine; installing is refused (before any file is copied) with an actionable message.
        message(WARNING "CyVitryx: tracing uses a FetchContent copy of CyInsightLib. This build tree can be used "
                        "as is, but 'cmake --install' is disabled: install CyInsightLib 0.1.1 (or provide the "
                        "CyInsightLib::CyInsightLib target) and reconfigure with CYVITRYX_TRACE_FETCH=OFF to "
                        "produce an installable traced package.")
        install(CODE [[
            message(FATAL_ERROR
                "CyVitryx: refusing to install a traced build whose CyInsightLib runtime was fetched with "
                "FetchContent and is not installed (the exported package would require a missing "
                "CyInsightLib dependency). Install CyInsightLib 0.1.1, reconfigure with CYVITRYX_TRACE_FETCH=OFF "
                "so the installed package is found, then install again.")
        ]] ALL_COMPONENTS)
    endif()
endif()

function(cyvitryx_apply_tracing target_name)
    target_include_directories(${target_name} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../src")
    target_compile_definitions(${target_name} PRIVATE CYVITRYX_TRACE_ENABLED=$<BOOL:${CYVITRYX_TRACE}>)
    if(CYVITRYX_TRACE)
        # A fetched runtime belongs to the host build, not our export set.
        # CyVitryxConfig restores the link to the host's common installed target.
        target_link_libraries(${target_name} PRIVATE $<BUILD_INTERFACE:CyInsightLib::CyInsightLib>)
    endif()
endfunction()
