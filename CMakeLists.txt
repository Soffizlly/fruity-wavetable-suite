cmake_minimum_required(VERSION 3.20)
project(FruityWavetableSuite VERSION 0.1.16 LANGUAGES CXX)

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
    target_compile_options(fwt_core PUBLIC -fno-char8_t PRIVATE -O3 -ffast-math -fvisibility=hidden -Wno-deprecated-declarations)
    target_link_libraries(fwt_core PUBLIC "-framework Cocoa" "-framework CoreGraphics" dl)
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
            target_compile_options(${TARGET_ID} PRIVATE -O3 -ffast-math -fvisibility=hidden -Wno-deprecated-declarations)
        endif()
    endif()
    target_link_libraries(${TARGET_ID} PRIVATE fwt_core)
endfunction()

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

add_fl_native_plugin(fruity_phat "Multiband Dynamics"
    src/plugins/fruity_phat/FruityPhatPlugin.cpp
    src/plugins/fruity_phat/FruityPhat.def
)

add_fl_native_plugin(fruity_phase_rotator "Fruity Phase Rotator"
    src/plugins/fruity_phase_rotator/FruityPhaseRotatorPlugin.cpp
    src/plugins/fruity_phase_rotator/FruityPhaseRotator.def
)

enable_testing()

add_executable(fwt_test_suite
    tests/test_suite_main.cpp
    src/plugins/fruity_wavetable/FruityWavetablePlugin.cpp
    src/plugins/fruity_wrap/FruityWrapPlugin.cpp
    src/plugins/fruity_unison/FruityUnisonPlugin.cpp
    src/plugins/fruity_phat/FruityPhatPlugin.cpp
    src/plugins/fruity_phase_rotator/FruityPhaseRotatorPlugin.cpp
)
target_link_libraries(fwt_test_suite PRIVATE fwt_core)
target_compile_definitions(fwt_test_suite PRIVATE FWT_STATIC_TEST_BUILD)
add_dependencies(fwt_test_suite fruity_wavetable fruity_wrap fruity_unison fruity_phat fruity_phase_rotator)
set_target_properties(fwt_test_suite PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
if(MSVC)
    target_compile_options(fwt_test_suite PRIVATE /O2 /EHsc /W3 /utf-8)
elseif(APPLE)
    target_compile_options(fwt_test_suite PRIVATE -O2 -Wno-deprecated-declarations)
endif()

add_test(NAME FruityWavetableSuiteTests COMMAND fwt_test_suite)
