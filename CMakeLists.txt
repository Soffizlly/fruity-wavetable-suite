cmake_minimum_required(VERSION 3.20)
project(FruityWavetableSuite VERSION 0.1.34 LANGUAGES CXX)

option(FWT_BUILD_PLUGINS "Build native FL Studio shared plugin libraries" ON)
option(FWT_BUILD_DEV_PLUGINS "Build * Dev live hot-reload FL Studio plugins" ON)
option(FWT_BUILD_TESTS "Build Fruity Wavetable Suite test executable" ON)

if(APPLE)
    enable_language(OBJCXX)
    if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
        set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0")
    endif()
    if(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64")
    endif()
endif()

add_library(flsdk STATIC
    external/flsdk/fp_plugclass.cpp
    external/flsdk/fp_cplug.cpp
    external/flsdk/fp_extra.cpp
    external/flsdk/fp_pathmanager.cpp
)
target_include_directories(flsdk PUBLIC external/flsdk)
set_target_properties(flsdk PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    POSITION_INDEPENDENT_CODE ON
)
if(MSVC)
    target_compile_definitions(flsdk PUBLIC _CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(flsdk PRIVATE /Zc:strictStrings- /W1)
elseif(APPLE)
    target_compile_options(flsdk PRIVATE -O3 -fvisibility=hidden -Wno-deprecated-declarations -Wno-writable-strings)
endif()

add_library(fwt_core STATIC
    src/dsp/WavetableData.cpp
    src/dsp/OscillatorEngine.cpp
    src/dsp/PhatDynamicsEngine.cpp
    src/dsp/PhaseRotatorEngine.cpp
    src/link/FruityLinkHub.cpp
    src/ui/VectorCanvas.cpp
    src/ui/FLWidgets.cpp
    $<$<NOT:$<BOOL:${APPLE}>>:src/ui/PlatformWindow_Win32.cpp>
    $<$<BOOL:${APPLE}>:src/ui/PlatformWindow_Mac.mm>
)
target_include_directories(fwt_core PUBLIC
    src
    external/flsdk
    external/pocketfft
    external/stb
    "${CMAKE_CURRENT_SOURCE_DIR}/external/signalsmith"
)
target_link_libraries(fwt_core PUBLIC flsdk)
set_target_properties(fwt_core PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    POSITION_INDEPENDENT_CODE ON
)
if(MSVC)
    target_compile_definitions(fwt_core PUBLIC _CRT_SECURE_NO_WARNINGS NOMINMAX _SILENCE_CXX20_U8PATH_DEPRECATION_WARNING)
    target_compile_options(fwt_core PUBLIC /Zc:char8_t- /utf-8 PRIVATE /O2 /fp:fast /EHsc /W3)
    target_link_libraries(fwt_core PUBLIC user32 gdi32 shell32 ole32 comdlg32)
elseif(APPLE)
    set_source_files_properties(src/ui/PlatformWindow_Mac.mm PROPERTIES
        COMPILE_FLAGS "-fobjc-arc -fno-char8_t -std=gnu++20"
    )
    target_compile_options(fwt_core PUBLIC -fno-char8_t PRIVATE -O3 -fvisibility=hidden -Wno-deprecated-declarations)
    target_link_libraries(fwt_core PUBLIC "-framework Cocoa" "-framework CoreGraphics" dl)
endif()

# Embed JSON layouts & themes at build time into generated_layouts/EmbeddedLayouts.hpp
set(FWT_EMBEDDED_LAYOUTS_HDR "${CMAKE_CURRENT_BINARY_DIR}/generated_layouts/EmbeddedLayouts.hpp")
set(FWT_LAYOUT_INPUTS
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/themes/fl_default.fui-theme.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/themes/fl_maximus.fui-theme.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/layouts/fruity_phase_rotator.fui.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/layouts/fruity_phat.fui.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/layouts/fruity_wrap.fui.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/layouts/fruity_unison.fui.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/layouts/vfx_unison.fui.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/layouts/fruity_wavetable.fui.json"
)
add_custom_command(
    OUTPUT "${FWT_EMBEDDED_LAYOUTS_HDR}"
    COMMAND "${CMAKE_COMMAND}"
        "-DROOT_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
        "-DOUT_FILE=${FWT_EMBEDDED_LAYOUTS_HDR}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedLayouts.cmake"
    DEPENDS ${FWT_LAYOUT_INPUTS} "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedLayouts.cmake"
    COMMENT "Embedding FL Studio UI layouts & themes into EmbeddedLayouts.hpp"
    VERBATIM
)
# Also generate once at configure time so IDE/build tools always find the header
execute_process(
    COMMAND "${CMAKE_COMMAND}"
        "-DROOT_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
        "-DOUT_FILE=${FWT_EMBEDDED_LAYOUTS_HDR}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedLayouts.cmake"
)

add_library(fwt_layout STATIC
    src/ui/layout/LayoutModel.cpp
    src/ui/layout/LayoutJson.cpp
    src/ui/layout/LayoutHitTest.cpp
    src/ui/layout/LayoutRenderer.cpp
    src/ui/layout/DevHotReload.cpp
    src/ui/visualizers/FLVisualizers.cpp
    "${FWT_EMBEDDED_LAYOUTS_HDR}"
)
target_include_directories(fwt_layout PUBLIC
    src
    external/nlohmann
    "${CMAKE_CURRENT_BINARY_DIR}/generated_layouts"
)
target_compile_definitions(fwt_layout PUBLIC
    JSON_HAS_FILESYSTEM=0
    JSON_HAS_EXPERIMENTAL_FILESYSTEM=0
    "FWT_SOURCE_ROOT_STR=\"${CMAKE_CURRENT_SOURCE_DIR}\""
)
target_link_libraries(fwt_layout PUBLIC fwt_core)
set_target_properties(fwt_layout PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    POSITION_INDEPENDENT_CODE ON
)
if(MSVC)
    target_compile_options(fwt_layout PRIVATE /O2 /EHsc /W3 /utf-8)
elseif(APPLE)
    target_compile_options(fwt_layout PRIVATE -O3 -fvisibility=hidden -Wno-deprecated-declarations)
endif()

function(add_fl_native_plugin TARGET_ID OUTPUT_NAME SRC_CPP DEF_FILE)
    if(WIN32)
        add_library(${TARGET_ID} SHARED ${SRC_CPP} ${DEF_FILE})
        set_target_properties(${TARGET_ID} PROPERTIES
            OUTPUT_NAME "${OUTPUT_NAME}_x64"
            PREFIX ""
            SUFFIX ".dll"
            CXX_STANDARD 20
            CXX_STANDARD_REQUIRED ON
        )
        if(MSVC)
            target_compile_options(${TARGET_ID} PRIVATE /O2 /fp:fast /EHsc /W3 /utf-8)
        endif()
    else()
        # Verified on macOS FL Studio 2026 (Apple Silicon & Intel): native Fruity plugins MUST be named <Name>_x64.dylib
        add_library(${TARGET_ID} SHARED ${SRC_CPP})
        set_target_properties(${TARGET_ID} PROPERTIES
            OUTPUT_NAME "${OUTPUT_NAME}_x64"
            PREFIX ""
            SUFFIX ".dylib"
            CXX_STANDARD 20
            CXX_STANDARD_REQUIRED ON
        )
        if(APPLE)
            target_compile_options(${TARGET_ID} PRIVATE -O3 -fvisibility=hidden -Wno-deprecated-declarations)
        endif()
    endif()
    target_link_libraries(${TARGET_ID} PRIVATE fwt_layout fwt_core)
endfunction()

if(FWT_BUILD_PLUGINS)
    add_fl_native_plugin(fruity_wavetable "Fruity Wavetable"
        src/plugins/fruity_wavetable/FruityWavetablePlugin.cpp
        src/plugins/fruity_wavetable/FruityWavetable.def
    )

    add_fl_native_plugin(fruity_wrap "Fruity Warp Distortion"
        src/plugins/fruity_wrap/FruityWrapPlugin.cpp
        src/plugins/fruity_wrap/FruityWrap.def
    )

    add_fl_native_plugin(fruity_unison "Fruity Unison"
        src/plugins/fruity_unison/FruityUnisonPlugin.cpp
        src/plugins/fruity_unison/FruityUnison.def
    )

    add_fl_native_plugin(fruity_unison_legacy "Fruity Unison (Legacy)"
        src/plugins/fruity_unison_legacy/FruityUnisonLegacyPlugin.cpp
        src/plugins/fruity_unison_legacy/FruityUnisonLegacy.def
    )

    add_fl_native_plugin(vfx_unison "VFX Unison"
        src/plugins/vfx_unison/VfxUnisonPlugin.cpp
        src/plugins/vfx_unison/VfxUnison.def
    )

    add_fl_native_plugin(fruity_phat "Multiband Dynamics"
        src/plugins/fruity_phat/FruityPhatPlugin.cpp
        src/plugins/fruity_phat/FruityPhat.def
    )

    add_fl_native_plugin(fruity_phase_rotator "Fruity Phase Rotator"
        src/plugins/fruity_phase_rotator/FruityPhaseRotatorPlugin.cpp
        src/plugins/fruity_phase_rotator/FruityPhaseRotator.def
    )

    if(FWT_BUILD_DEV_PLUGINS)
        add_fl_native_plugin(fruity_wavetable_dev "Fruity Wavetable Dev"
            src/plugins/fruity_wavetable/FruityWavetablePlugin.cpp
            src/plugins/fruity_wavetable/FruityWavetable.def
        )
        target_compile_definitions(fruity_wavetable_dev PRIVATE FWT_DEV_HOT_RELOAD=1)

        add_fl_native_plugin(fruity_wrap_dev "Fruity Warp Distortion Dev"
            src/plugins/fruity_wrap/FruityWrapPlugin.cpp
            src/plugins/fruity_wrap/FruityWrap.def
        )
        target_compile_definitions(fruity_wrap_dev PRIVATE FWT_DEV_HOT_RELOAD=1)

        add_fl_native_plugin(fruity_unison_dev "Fruity Unison Dev"
            src/plugins/fruity_unison/FruityUnisonPlugin.cpp
            src/plugins/fruity_unison/FruityUnison.def
        )
        target_compile_definitions(fruity_unison_dev PRIVATE FWT_DEV_HOT_RELOAD=1)

        add_fl_native_plugin(vfx_unison_dev "VFX Unison Dev"
            src/plugins/vfx_unison/VfxUnisonPlugin.cpp
            src/plugins/vfx_unison/VfxUnison.def
        )
        target_compile_definitions(vfx_unison_dev PRIVATE FWT_DEV_HOT_RELOAD=1)

        add_fl_native_plugin(fruity_phat_dev "Multiband Dynamics Dev"
            src/plugins/fruity_phat/FruityPhatPlugin.cpp
            src/plugins/fruity_phat/FruityPhat.def
        )
        target_compile_definitions(fruity_phat_dev PRIVATE FWT_DEV_HOT_RELOAD=1)

        add_fl_native_plugin(fruity_phase_rotator_dev "Fruity Phase Rotator Dev"
            src/plugins/fruity_phase_rotator/FruityPhaseRotatorPlugin.cpp
            src/plugins/fruity_phase_rotator/FruityPhaseRotator.def
        )
        target_compile_definitions(fruity_phase_rotator_dev PRIVATE FWT_DEV_HOT_RELOAD=1)
    endif()
endif()

if(FWT_BUILD_TESTS)
    enable_testing()

    add_executable(fwt_test_suite
        tests/test_suite_main.cpp
        src/plugins/fruity_wavetable/FruityWavetablePlugin.cpp
        src/plugins/fruity_wrap/FruityWrapPlugin.cpp
        src/plugins/fruity_unison/FruityUnisonPlugin.cpp
        src/plugins/fruity_unison_legacy/FruityUnisonLegacyPlugin.cpp
        src/plugins/vfx_unison/VfxUnisonPlugin.cpp
        src/plugins/fruity_phat/FruityPhatPlugin.cpp
        src/plugins/fruity_phase_rotator/FruityPhaseRotatorPlugin.cpp
    )
    target_link_libraries(fwt_test_suite PRIVATE fwt_layout fwt_core)
    target_compile_definitions(fwt_test_suite PRIVATE FWT_STATIC_TEST_BUILD)
    if(FWT_BUILD_PLUGINS)
        add_dependencies(fwt_test_suite fruity_wavetable fruity_wrap fruity_unison fruity_unison_legacy vfx_unison fruity_phat fruity_phase_rotator)
        if(FWT_BUILD_DEV_PLUGINS)
            add_dependencies(fwt_test_suite fruity_wavetable_dev fruity_wrap_dev fruity_unison_dev vfx_unison_dev fruity_phat_dev fruity_phase_rotator_dev)
        endif()
    endif()
    set_target_properties(fwt_test_suite PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
    if(MSVC)
        target_compile_options(fwt_test_suite PRIVATE /O2 /EHsc /W3 /utf-8)
    elseif(APPLE)
        target_compile_options(fwt_test_suite PRIVATE -O2 -Wno-deprecated-declarations)
    endif()

    add_test(NAME FruityWavetableSuiteTests COMMAND fwt_test_suite)
endif()
