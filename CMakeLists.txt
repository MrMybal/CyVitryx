cmake_minimum_required(VERSION 3.24)
project(CyVitryx VERSION 0.2.0 LANGUAGES CXX)

# CyVitryx — Shader-Driven In-Game UI, HUD & Diegetic 3D UI Engine of Cyngine.
# Copyright (c) 2026 MrMybal CyberAlien — MIT License.
# Zero Vulkan / Cyveyl / CyPylor / CyPhonyr / CyKive dependency in CyVitryx::Core.
# Normal builds use installed/vendored dependencies. Tracing can fetch CyInsightLib.

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

option(CYVITRYX_BUILD_TESTS "Build CyVitryx CPU regression tests" OFF)
option(CYVITRYX_BUILD_GPU_TESTS "Build headless Vulkan 1.3 UI shader validation tests (vendored volk)" OFF)
option(CYVITRYX_BUILD_MEASUREMENTS "Build CyVitryx performance and zero-alloc benchmarks" OFF)
option(CYVITRYX_BUILD_EXAMPLES "Build CyVitryx examples" OFF)
option(CYVITRYX_ENABLE_CYVEYL "Build optional CyVitryx::CyveylExtension (requires installed Cyveyl)" OFF)
option(CYVITRYX_SANITIZE_ADDRESS "Enable AddressSanitizer for validation builds" OFF)
option(CYVITRYX_REQUIRE_VALIDATION_LAYERS "Fail GPU tests if VK_LAYER_KHRONOS_validation is unavailable" OFF)
set(CYVITRYX_VK_LAYER_PATH "" CACHE PATH "Optional directory containing VkLayer_khronos_validation.json")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(cmake/SlangShaders.cmake)
include(cmake/CyInsight.cmake)

function(cyvitryx_apply_strict_flags target_name)
    if(MSVC)
        target_compile_options(${target_name} PRIVATE
            /W4 /permissive- /utf-8 /Zc:__cplusplus /fp:precise /wd4324)
    else()
        target_compile_options(${target_name} PRIVATE
            -Wall -Wextra -Wpedantic -fno-fast-math -ffp-contract=off)
    endif()
endfunction()

function(cyvitryx_apply_sanitizer target_name)
    if(CYVITRYX_SANITIZE_ADDRESS AND TARGET ${target_name})
        if(MSVC)
            target_compile_options(${target_name} PRIVATE /fsanitize=address /Zi)
            target_link_options(${target_name} PRIVATE /DEBUG /INCREMENTAL:NO)
            # CySokl/CySkalyr are normally built without ASan: disable the STL container annotations so the
            # 'annotate_string'/'annotate_vector' link-time checks (LNK2038) match the uninstrumented libraries.
            target_compile_definitions(${target_name} PRIVATE _DISABLE_STRING_ANNOTATION _DISABLE_VECTOR_ANNOTATION)
        else()
            target_compile_options(${target_name} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
            target_link_options(${target_name} PRIVATE -fsanitize=address,undefined)
        endif()
    endif()
endfunction()

# MSVC ASan executables load clang_rt.asan_dynamic-x86_64.dll from the compiler's bin directory:
# put it on PATH for ctest so `ctest --preset windows-x64-asan` runs without a developer prompt.
function(cyvitryx_sanitizer_test_env test_name)
    if(CYVITRYX_SANITIZE_ADDRESS AND MSVC)
        get_filename_component(_cyv_msvc_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
        set_property(TEST ${test_name} APPEND PROPERTY ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${_cyv_msvc_bin}")
    endif()
endfunction()

# ---------------------------------------------------------------------------
# Cyngine base libraries: CySokl 0.3.1 & CySkalyr 0.12.0 (official installed packages only)
# ---------------------------------------------------------------------------
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(_cyv_dep_prefix_name "install-linux")
else()
    set(_cyv_dep_prefix_name "install")
endif()
get_filename_component(_cyv_cysokl_hint "${CMAKE_CURRENT_SOURCE_DIR}/../CySokl/build/${_cyv_dep_prefix_name}" ABSOLUTE)
get_filename_component(_cyv_cyskalyr_hint "${CMAKE_CURRENT_SOURCE_DIR}/../CySkalyr/build/${_cyv_dep_prefix_name}" ABSOLUTE)
find_package(CySokl 0.3.1 CONFIG REQUIRED PATHS "${_cyv_cysokl_hint}")
find_package(CySkalyr 0.12.0 CONFIG REQUIRED PATHS "${_cyv_cyskalyr_hint}")

get_target_property(_cyv_cysokl_type CySokl::CySokl TYPE)
get_target_property(_cyv_cyskalyr_type CySkalyr::CySkalyr TYPE)
if(NOT _cyv_cysokl_type STREQUAL _cyv_cyskalyr_type)
    message(FATAL_ERROR "CyVitryx: CySokl (${_cyv_cysokl_type}) and CySkalyr (${_cyv_cyskalyr_type}) must use the same flavour (static or shared)")
endif()
message(STATUS "CyVitryx: CySokl ${CySokl_VERSION} (${_cyv_cysokl_type}, ${CySokl_DIR})")
message(STATUS "CyVitryx: CySkalyr ${CySkalyr_VERSION} (${_cyv_cyskalyr_type}, ${CySkalyr_DIR})")

function(cyvitryx_copy_runtime_dlls target_name)
    if(WIN32 AND (_cyv_cyskalyr_type STREQUAL "SHARED_LIBRARY" OR CYVITRYX_TRACE_SHARED_RUNTIME))
        add_custom_command(TARGET ${target_name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:${target_name}> $<TARGET_FILE_DIR:${target_name}>
            COMMAND_EXPAND_LISTS)
    endif()
endfunction()

# ---------------------------------------------------------------------------
# CyVitryx::Core — retained widget tree, layout, styles, materials, text,
# animations, MVVM binding, .cyui codec, EditorApi, input/focus, WorldSpaceUi, DrawList
# ---------------------------------------------------------------------------
add_library(CyVitryxCore STATIC
    src/core/Core.cpp
    src/style/Style.cpp
    src/style/UiMaterial.cpp
    src/layout/LayoutEngine.cpp
    src/text/FontAtlas.cpp
    src/text/RichText.cpp
    src/text/Localization.cpp
    src/anim/Timeline.cpp
    src/anim/SpringAnimator.cpp
    src/anim/StateTransition.cpp
    src/binding/DataBinding.cpp
    src/document/UiDocument.cpp
    src/document/Templates.cpp
    src/document/EditorApi.cpp
    src/input/PromptProvider.cpp
    src/input/SpatialFocus.cpp
    src/world/WorldSpaceUi.cpp
    src/runtime/UiContext.cpp
    src/widgets/Widget.cpp
    src/widgets/Containers.cpp
    src/widgets/Virtualized.cpp
    src/widgets/Controls.cpp
    src/widgets/DragAndDrop.cpp
    src/render/DrawListBuilder.cpp
)
add_library(CyVitryx::Core ALIAS CyVitryxCore)
# core/Version.h is generated from project(VERSION): a single source of truth for the version number.
set(CYVITRYX_GENERATED_INCLUDE_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/include")
configure_file(src/core/Version.h.in "${CYVITRYX_GENERATED_INCLUDE_DIR}/cyvitryx/core/Version.h" @ONLY)
set_target_properties(CyVitryxCore PROPERTIES
    EXPORT_NAME Core
    DEBUG_POSTFIX "d"
    POSITION_INDEPENDENT_CODE ON
)
target_compile_features(CyVitryxCore PUBLIC cxx_std_20)
target_include_directories(CyVitryxCore
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${CYVITRYX_GENERATED_INCLUDE_DIR}>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb
)
find_package(Threads REQUIRED)
target_link_libraries(CyVitryxCore PUBLIC CySkalyr::CySkalyr CySokl::CySokl Threads::Threads)
cyvitryx_apply_strict_flags(CyVitryxCore)
cyvitryx_apply_sanitizer(CyVitryxCore)
cyvitryx_apply_tracing(CyVitryxCore)

# ---------------------------------------------------------------------------
# CyVitryx::GpuShaders — Slang UI shader library (+ CyVitryx_SHADERS_DIR export)
# ---------------------------------------------------------------------------
set(CYVITRYX_SHADER_LIBRARY
    shaders/cyvitryx/CyVitryxShared.slang
    shaders/cyvitryx/UiMaterialInterface.slang
    shaders/cyvitryx/UiSdfPrimitives.slang
    shaders/cyvitryx/UiMsdfText.slang
    shaders/cyvitryx/UiBackdropBlur.slang
    shaders/cyvitryx/UiEffectsLib.slang
    shaders/cyvitryx/UiComposite.slang
)
set(CYVITRYX_INSTALL_SHADERS_DIR "${CMAKE_INSTALL_DATADIR}/CyVitryx/shaders")
set(CyVitryx_SHADERS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/shaders" CACHE INTERNAL "CyVitryx Slang shader library root")
set(CYVITRYX_SPV_DIR "${CMAKE_CURRENT_BINARY_DIR}/shaders/spv")

add_library(CyVitryxGpuShaders INTERFACE)
add_library(CyVitryx::GpuShaders ALIAS CyVitryxGpuShaders)
set_target_properties(CyVitryxGpuShaders PROPERTIES EXPORT_NAME GpuShaders)
target_link_libraries(CyVitryxGpuShaders INTERFACE CyVitryxCore)
target_compile_definitions(CyVitryxGpuShaders INTERFACE
    "$<BUILD_INTERFACE:CYVITRYX_SHADERS_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/shaders\">"
    "$<BUILD_INTERFACE:CYVITRYX_SHARED_INCLUDE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/include\">"
    "$<BUILD_INTERFACE:CYVITRYX_SPV_DIR=\"${CYVITRYX_SPV_DIR}\">"
    "$<INSTALL_INTERFACE:CYVITRYX_SHADERS_DIR=\"$<INSTALL_PREFIX>/${CYVITRYX_INSTALL_SHADERS_DIR}\">"
    "$<INSTALL_INTERFACE:CYVITRYX_SHARED_INCLUDE_DIR=\"$<INSTALL_PREFIX>/${CMAKE_INSTALL_INCLUDEDIR}\">"
)
if(CYVITRYX_HAS_SLANGC)
    target_compile_definitions(CyVitryxGpuShaders INTERFACE
        "$<BUILD_INTERFACE:CYVITRYX_SLANGC_PATH=\"${CYVITRYX_SLANGC_EXECUTABLE}\">")

    set(_cyv_shader_includes
        "${CMAKE_CURRENT_SOURCE_DIR}/shaders/cyvitryx"
        "${CMAKE_CURRENT_SOURCE_DIR}/shaders"
        "${CMAKE_CURRENT_SOURCE_DIR}/include")
    set(_cyv_shader_deps
        ${CYVITRYX_SHADER_LIBRARY}
        include/cyvitryx/shared/GpuCommon.h
        include/cyvitryx/shared/GpuUiDraw.h)
    list(TRANSFORM _cyv_shader_deps PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/")

    set(_cyv_spv_outputs)
    cyvitryx_compile_slang(
        SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/shaders/cyvitryx/UiBackdropBlur.slang"
        ENTRY csKawaseDownsample STAGE compute
        OUTPUT "${CYVITRYX_SPV_DIR}/UiBackdropBlur.csKawaseDownsample.spv"
        INCLUDE_DIRS ${_cyv_shader_includes} DEPENDS ${_cyv_shader_deps})
    list(APPEND _cyv_spv_outputs "${CYVITRYX_SPV_DIR}/UiBackdropBlur.csKawaseDownsample.spv")

    cyvitryx_compile_slang(
        SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/shaders/cyvitryx/UiBackdropBlur.slang"
        ENTRY csKawaseUpsample STAGE compute
        OUTPUT "${CYVITRYX_SPV_DIR}/UiBackdropBlur.csKawaseUpsample.spv"
        INCLUDE_DIRS ${_cyv_shader_includes} DEPENDS ${_cyv_shader_deps})
    list(APPEND _cyv_spv_outputs "${CYVITRYX_SPV_DIR}/UiBackdropBlur.csKawaseUpsample.spv")

    cyvitryx_compile_slang(
        SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/shaders/cyvitryx/UiComposite.slang"
        ENTRY csUiComposite STAGE compute
        OUTPUT "${CYVITRYX_SPV_DIR}/UiComposite.csUiComposite.spv"
        INCLUDE_DIRS ${_cyv_shader_includes} DEPENDS ${_cyv_shader_deps})
    list(APPEND _cyv_spv_outputs "${CYVITRYX_SPV_DIR}/UiComposite.csUiComposite.spv")

    add_custom_target(CyVitryxShaderValidation ALL DEPENDS ${_cyv_spv_outputs})
endif()

# ---------------------------------------------------------------------------
# CyVitryx::CyVitryx — Umbrella target (Core + GpuShaders)
# ---------------------------------------------------------------------------
add_library(CyVitryxUmbrella INTERFACE)
add_library(CyVitryx::CyVitryx ALIAS CyVitryxUmbrella)
set_target_properties(CyVitryxUmbrella PROPERTIES EXPORT_NAME CyVitryx)
target_link_libraries(CyVitryxUmbrella INTERFACE CyVitryxCore CyVitryxGpuShaders)

set(CYVITRYX_EXPORT_TARGETS CyVitryxCore CyVitryxGpuShaders CyVitryxUmbrella)

# ---------------------------------------------------------------------------
# CyVitryx::VulkanRunner — opt-in headless Vulkan 1.3 GPU UI test runner (vendored volk).
# Build-tree test tool only: its header (src/vulkan/VulkanUiRunner.h) is private and it embeds build-tree
# shader paths, so it is neither installed nor exported.
# ---------------------------------------------------------------------------
if(CYVITRYX_BUILD_GPU_TESTS)
    enable_language(C)
    add_library(CyVitryxVulkanRunner STATIC
        src/vulkan/VulkanUiRunner.cpp
        third_party/volk/volk.c
    )
    add_library(CyVitryx::VulkanRunner ALIAS CyVitryxVulkanRunner)
    set_target_properties(CyVitryxVulkanRunner PROPERTIES
        EXPORT_NAME VulkanRunner
        DEBUG_POSTFIX "d"
        POSITION_INDEPENDENT_CODE ON
    )
    target_link_libraries(CyVitryxVulkanRunner PUBLIC CyVitryxGpuShaders)
    target_include_directories(CyVitryxVulkanRunner
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/src
            ${CMAKE_CURRENT_SOURCE_DIR}/third_party/volk
            ${CMAKE_CURRENT_SOURCE_DIR}/third_party/vulkan-headers/include
    )
    target_compile_definitions(CyVitryxVulkanRunner PRIVATE VK_NO_PROTOTYPES)
    if(MSVC)
        set_source_files_properties(third_party/volk/volk.c PROPERTIES COMPILE_OPTIONS "/W0")
    else()
        set_source_files_properties(third_party/volk/volk.c PROPERTIES COMPILE_OPTIONS "-w")
        target_link_libraries(CyVitryxVulkanRunner PRIVATE ${CMAKE_DL_LIBS})
    endif()
    cyvitryx_apply_strict_flags(CyVitryxVulkanRunner)
    cyvitryx_apply_sanitizer(CyVitryxVulkanRunner)
    cyvitryx_apply_tracing(CyVitryxVulkanRunner)
    if(TARGET CyVitryxShaderValidation)
        add_dependencies(CyVitryxVulkanRunner CyVitryxShaderValidation)
    endif()
endif()

# ---------------------------------------------------------------------------
# CyVitryx::CyveylExtension — optional (OFF by default). Plugs CyVitryx into Cyveyl's RenderGraph
# via cyveyl::renderer::IRenderExtension (RenderStage::UiOverlay & TransparentAndVolumetric).
# Never creates a second VkDevice.
# ---------------------------------------------------------------------------
set(_cyv_cyveyl_hint "${CMAKE_CURRENT_SOURCE_DIR}/../Cyveyl/build/install")
if(NOT CYVITRYX_ENABLE_CYVEYL AND EXISTS "${_cyv_cyveyl_hint}/lib/cmake/Cyveyl/CyveylConfig.cmake")
    message(STATUS "CyVitryx: Cyveyl package detected at ${_cyv_cyveyl_hint} — configure with "
                   "-DCYVITRYX_ENABLE_CYVEYL=ON to build CyVitryx::CyveylExtension")
endif()
if(CYVITRYX_ENABLE_CYVEYL)
    if(EXISTS "${_cyv_cyveyl_hint}")
        list(APPEND CMAKE_PREFIX_PATH "${_cyv_cyveyl_hint}")
        # Cyveyl 2.3 requires Cyprisme 0.8 (package Cyprisme, installed by the sibling Cyprism repository).
        get_filename_component(_cyv_cyprisme_hint "${CMAKE_CURRENT_SOURCE_DIR}/../Cyprism/build/install" ABSOLUTE)
        if(EXISTS "${_cyv_cyprisme_hint}")
            list(APPEND CMAKE_PREFIX_PATH "${_cyv_cyprisme_hint}")
        endif()
    endif()
    find_package(Cyveyl 2.3.0 CONFIG REQUIRED)
    message(STATUS "CyVitryx: building CyVitryx::CyveylExtension against Cyveyl ${Cyveyl_VERSION} (${Cyveyl_DIR})")
    add_library(CyVitryxCyveylExtension STATIC src/integration/CyveylUiExtension.cpp)
    add_library(CyVitryx::CyveylExtension ALIAS CyVitryxCyveylExtension)
    set_target_properties(CyVitryxCyveylExtension PROPERTIES
        EXPORT_NAME CyveylExtension
        DEBUG_POSTFIX "d"
        POSITION_INDEPENDENT_CODE ON
    )
    target_link_libraries(CyVitryxCyveylExtension PUBLIC CyVitryxGpuShaders Cyveyl::Cyveyl)
    cyvitryx_apply_strict_flags(CyVitryxCyveylExtension)
    cyvitryx_apply_sanitizer(CyVitryxCyveylExtension)
    cyvitryx_apply_tracing(CyVitryxCyveylExtension)
    list(APPEND CYVITRYX_EXPORT_TARGETS CyVitryxCyveylExtension)
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(CYVITRYX_BUILD_TESTS)
    enable_testing()
    function(cyvitryx_add_test name source)
        add_executable(${name} ${source})
        target_link_libraries(${name} PRIVATE CyVitryx::Core ${ARGN})
        target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        cyvitryx_apply_strict_flags(${name})
        cyvitryx_apply_sanitizer(${name})
        cyvitryx_copy_runtime_dlls(${name})
        add_test(NAME ${name} COMMAND ${name})
        cyvitryx_sanitizer_test_env(${name})
    endfunction()

    cyvitryx_add_test(cyvitryx_contracts tests/Contracts.cpp CyVitryx::GpuShaders)
    cyvitryx_add_test(cyvitryx_layout_widgets tests/LayoutAndWidgetsRegression.cpp)
    cyvitryx_add_test(cyvitryx_text_document tests/TextAndDocumentRegression.cpp)
    cyvitryx_add_test(cyvitryx_anim_focus tests/AnimationAndFocusRegression.cpp)
    cyvitryx_add_test(cyvitryx_trace tests/TraceIntegration.cpp)
    cyvitryx_apply_tracing(cyvitryx_trace)
    if(CYVITRYX_TRACE)
        target_link_libraries(cyvitryx_trace PRIVATE CyInsightLib::Trace)
    endif()
    if(CYVITRYX_BUILD_GPU_TESTS)
        cyvitryx_add_test(cyvitryx_gpu_ui_parity tests/GpuUiParityRegression.cpp CyVitryx::VulkanRunner)
        target_include_directories(cyvitryx_gpu_ui_parity PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
        if(CYVITRYX_VK_LAYER_PATH)
            set_tests_properties(cyvitryx_gpu_ui_parity PROPERTIES ENVIRONMENT "VK_ADD_LAYER_PATH=${CYVITRYX_VK_LAYER_PATH}")
        endif()
    endif()
    if(CYVITRYX_ENABLE_CYVEYL)
        cyvitryx_add_test(cyvitryx_cyveyl_extension tests/CyveylExtensionSmoke.cpp CyVitryx::CyveylExtension)
    endif()
endif()

if(CYVITRYX_BUILD_MEASUREMENTS)
    enable_testing()
    add_executable(cyvitryx_measurements tests/Measurements.cpp)
    target_link_libraries(cyvitryx_measurements PRIVATE CyVitryx::Core)
    cyvitryx_apply_strict_flags(cyvitryx_measurements)
    cyvitryx_apply_sanitizer(cyvitryx_measurements)
    cyvitryx_copy_runtime_dlls(cyvitryx_measurements)
    add_test(NAME cyvitryx_measurements COMMAND cyvitryx_measurements)
    cyvitryx_sanitizer_test_env(cyvitryx_measurements)
endif()

if(CYVITRYX_BUILD_EXAMPLES)
    function(cyvitryx_add_example name source)
        add_executable(${name} ${source})
        target_link_libraries(${name} PRIVATE CyVitryx::CyVitryx)
        cyvitryx_apply_strict_flags(${name})
        cyvitryx_apply_sanitizer(${name})
        cyvitryx_copy_runtime_dlls(${name})
    endfunction()

    cyvitryx_add_example(cyvitryx_example_scifi_hud examples/SciFiHudWithSlangShaders.cpp)
    cyvitryx_add_example(cyvitryx_example_inventory_dnd examples/InventoryVirtualGridDragDrop.cpp)
    cyvitryx_add_example(cyvitryx_example_timeline_springs examples/TimelineAndSpringAnimationDemo.cpp)
    cyvitryx_add_example(cyvitryx_example_worldspace_cockpit examples/WorldSpaceCockpitPanel.cpp)
    cyvitryx_add_example(cyvitryx_example_trace examples/TraceUiFrames.cpp)
    cyvitryx_apply_tracing(cyvitryx_example_trace)
endif()

# ---------------------------------------------------------------------------
# Install & CMake package config
# ---------------------------------------------------------------------------
install(TARGETS ${CYVITRYX_EXPORT_TARGETS}
    EXPORT CyVitryxTargets
    ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
)
install(DIRECTORY include/cyvitryx DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
install(FILES "${CYVITRYX_GENERATED_INCLUDE_DIR}/cyvitryx/core/Version.h"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/cyvitryx/core")
install(DIRECTORY shaders/cyvitryx DESTINATION "${CYVITRYX_INSTALL_SHADERS_DIR}")
install(DIRECTORY third_party/licenses DESTINATION "${CMAKE_INSTALL_DATADIR}/CyVitryx")
install(FILES LICENSE VERSION.md third_party/manifest.json DESTINATION "${CMAKE_INSTALL_DATADIR}/CyVitryx")
install(FILES VERSION.fr.md DESTINATION "${CMAKE_INSTALL_DATADIR}/CyVitryx")
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Documentation/Documentation.html")
    install(DIRECTORY Documentation DESTINATION "${CMAKE_INSTALL_DATADIR}/CyVitryx")
endif()

configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CyVitryxConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/CyVitryxConfig.cmake"
    INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/CyVitryx"
    PATH_VARS CYVITRYX_INSTALL_SHADERS_DIR CMAKE_INSTALL_INCLUDEDIR
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/CyVitryxConfigVersion.cmake"
    VERSION "${PROJECT_VERSION}"
    # 0.x: minor versions are not API compatible (0.1 must not satisfy a request for 0.9).
    COMPATIBILITY SameMinorVersion
)
install(EXPORT CyVitryxTargets
    FILE CyVitryxTargets.cmake
    NAMESPACE CyVitryx::
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/CyVitryx"
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/CyVitryxConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/CyVitryxConfigVersion.cmake"
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/SlangShaders.cmake"
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/CyVitryx"
)
