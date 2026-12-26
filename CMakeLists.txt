cmake_minimum_required(VERSION 3.22)

if(CMAKE_HOST_APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Build Universal macOS binaries" FORCE)
endif()

if(CMAKE_HOST_APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version" FORCE)
endif()

project(GodEyeAmpModeler VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(GODEYE_BUILD_TESTS "Build GodEye unit and real-time safety tests" ON)
option(GODEYE_ENABLE_RTSAN "Enable Clang 20+ RealtimeSanitizer (-fsanitize=realtime)" OFF)
option(GODEYE_ENABLE_ASIO "Enable Steinberg ASIO support on Windows Standalone" ON)

set(GODEYE_JUCE_TAG "8.0.18-security" CACHE STRING "JUCE git tag to fetch")
set(GODEYE_NAM_TAG "main" CACHE STRING "NeuralAmpModelerCore git tag/branch to fetch")

include(FetchContent)

# ---------------------------------------------------------------------------
# JUCE 8 (use local .deps/JUCE if present, else FetchContent)
# ---------------------------------------------------------------------------
if(NOT DEFINED FETCHCONTENT_SOURCE_DIR_JUCE AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.deps/JUCE/CMakeLists.txt")
    set(FETCHCONTENT_SOURCE_DIR_JUCE "${CMAKE_CURRENT_SOURCE_DIR}/.deps/JUCE" CACHE PATH "" FORCE)
endif()

if(DEFINED GODEYE_JUCE_SOURCE_DIR AND EXISTS "${GODEYE_JUCE_SOURCE_DIR}/CMakeLists.txt")
    add_subdirectory("${GODEYE_JUCE_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/juce_build" EXCLUDE_FROM_ALL)
else()
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        ${GODEYE_JUCE_TAG}
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

# ---------------------------------------------------------------------------
# NeuralAmpModelerCore (compiled as a standalone static target; no upstream CMake run)
# ---------------------------------------------------------------------------
if(NOT DEFINED FETCHCONTENT_SOURCE_DIR_NAM_CORE AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.deps/nam_core/NAM/dsp.h")
    set(FETCHCONTENT_SOURCE_DIR_NAM_CORE "${CMAKE_CURRENT_SOURCE_DIR}/.deps/nam_core" CACHE PATH "" FORCE)
endif()

FetchContent_Declare(
    nam_core
    GIT_REPOSITORY https://github.com/sdatkinson/NeuralAmpModelerCore.git
    GIT_TAG        ${GODEYE_NAM_TAG}
    GIT_SHALLOW    TRUE
    GIT_SUBMODULES "Dependencies/eigen;Dependencies/nlohmann"
    SOURCE_SUBDIR  __godeye_skip_upstream_cmake__
)
FetchContent_MakeAvailable(nam_core)

file(GLOB_RECURSE GODEYE_NAM_SOURCES CONFIGURE_DEPENDS
    "${nam_core_SOURCE_DIR}/NAM/*.cpp"
    "${nam_core_SOURCE_DIR}/NAM/*.c"
)

add_library(GodEyeNamCore OBJECT ${GODEYE_NAM_SOURCES})
target_compile_features(GodEyeNamCore PUBLIC cxx_std_20)
target_compile_definitions(GodEyeNamCore PUBLIC NAM_ENABLE_A2_FAST)
if(WIN32)
    target_compile_definitions(GodEyeNamCore PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
endif()
target_include_directories(GodEyeNamCore SYSTEM PUBLIC
    "${nam_core_SOURCE_DIR}"
    "${nam_core_SOURCE_DIR}/NAM"
    "${nam_core_SOURCE_DIR}/Dependencies/eigen"
    "${nam_core_SOURCE_DIR}/Dependencies/nlohmann"
)
if(MSVC)
    target_compile_options(GodEyeNamCore PRIVATE "$<$<CONFIG:Release>:/O2>")
else()
    target_compile_options(GodEyeNamCore PRIVATE -O3)
endif()

# ---------------------------------------------------------------------------
# Bundled MIT/CC0 Assets (BinaryData)
# ---------------------------------------------------------------------------
juce_add_binary_data(GodEyeAssets SOURCES
    assets/captures/godeye_clean_studio.nam
    assets/captures/godeye_crunch_plexi.nam
    assets/captures/godeye_rhythm_modern.nam
    assets/captures/godeye_crunch_lead.nam
    assets/irs/godeye_1x12_combo.wav
    assets/irs/godeye_2x12_vintage.wav
    assets/irs/godeye_4x12_classic.wav
    assets/irs/godeye_4x12_modern.wav
)

# ---------------------------------------------------------------------------
# Shared DSP / State Sources (reused by plugin targets and test suite)
# ---------------------------------------------------------------------------
set(GODEYE_CORE_SOURCES
    source/PluginProcessor.h
    source/PluginProcessor.cpp
    source/PluginEditor.h
    source/PluginEditor.cpp
    source/StandaloneSupport.h
    source/StandaloneSupport.cpp
    source/dsp/AmpBlock.h
    source/dsp/AmpBlock.cpp
    source/dsp/BiquadFilter.h
    source/dsp/CabBlock.h
    source/dsp/CabBlock.cpp
    source/dsp/ChorusBlock.h
    source/dsp/ChorusBlock.cpp
    source/dsp/CompBlock.h
    source/dsp/CompBlock.cpp
    source/dsp/DelayBlock.h
    source/dsp/DelayBlock.cpp
    source/dsp/EqBlock.h
    source/dsp/EqBlock.cpp
    source/dsp/InputBlock.h
    source/dsp/InputBlock.cpp
    source/dsp/NoiseGateBlock.h
    source/dsp/NoiseGateBlock.cpp
    source/dsp/OutputBlock.h
    source/dsp/OutputBlock.cpp
    source/dsp/OverdriveBlock.h
    source/dsp/OverdriveBlock.cpp
    source/dsp/PolyphaseResampler.h
    source/dsp/PolyphaseResampler.cpp
    source/dsp/ReverbBlock.h
    source/dsp/ReverbBlock.cpp
    source/dsp/TunerEngine.h
    source/dsp/TunerEngine.cpp
    source/dsp/WahBlock.h
    source/dsp/WahBlock.cpp
    source/midi/MidiLearn.h
    source/midi/MidiLearn.cpp
    source/midi/MidiMapper.h
    source/midi/MidiMapper.cpp
    source/state/AssetLoader.h
    source/state/AssetLoader.cpp
    source/state/AssetStorage.h
    source/state/AssetStorage.cpp
    source/state/Parameters.h
    source/state/Parameters.cpp
    source/state/PresetManager.h
    source/state/PresetManager.cpp
    source/ui/FooterBar.h
    source/ui/FooterBar.cpp
    source/ui/GodEyeLookAndFeel.h
    source/ui/GodEyeLookAndFeel.cpp
    source/ui/PresetBrowserOverlay.h
    source/ui/PresetBrowserOverlay.cpp
    source/ui/SettingsPopover.h
    source/ui/SettingsPopover.cpp
    source/ui/SignalChainBar.h
    source/ui/SignalChainBar.cpp
    source/ui/TopBarComponent.h
    source/ui/TopBarComponent.cpp
    source/ui/TunerOverlay.h
    source/ui/TunerOverlay.cpp
    source/ui/panels/AmpPanel.h
    source/ui/panels/AmpPanel.cpp
    source/ui/panels/CabPanel.h
    source/ui/panels/CabPanel.cpp
    source/ui/panels/EffectPanels.h
    source/ui/panels/EffectPanels.cpp
    source/ui/panels/EqPanel.h
    source/ui/panels/EqPanel.cpp
    source/ui/panels/ModulePanelBase.h
)

# ---------------------------------------------------------------------------
# JUCE Plugin + Standalone App
# ---------------------------------------------------------------------------
if(APPLE)
    set(GODEYE_FORMATS AU VST3 Standalone)
else()
    set(GODEYE_FORMATS VST3 Standalone)
endif()

juce_add_plugin(GodEye
    COMPANY_NAME "GodEye Audio"
    COMPANY_WEBSITE "https://github.com/godeyeaudio/godeye"
    BUNDLE_ID "com.godeyeaudio.godeye"
    PLUGIN_MANUFACTURER_CODE Gdey
    PLUGIN_CODE Geam
    FORMATS ${GODEYE_FORMATS}
    PRODUCT_NAME "GodEye"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "GodEye Amp Modeler requires audio input access to process guitar signals from your audio interface."
    HARDENED_RUNTIME_ENABLED TRUE
    HARDENED_RUNTIME_OPTIONS com.apple.security.device.audio-input
)

juce_generate_juce_header(GodEye)

target_sources(GodEye PRIVATE
    ${GODEYE_CORE_SOURCES}
)

if(TARGET GodEye_Standalone)
    target_sources(GodEye_Standalone PRIVATE source/StandaloneHooks.cpp)
    target_include_directories(GodEye_Standalone PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/source")
endif()

target_include_directories(GodEye PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/source"
)

target_compile_definitions(GodEye PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    $<$<AND:$<BOOL:${WIN32}>,$<BOOL:${GODEYE_ENABLE_ASIO}>>:JUCE_ASIO=1>
)

target_link_libraries(GodEye
    PRIVATE
        GodEyeAssets
        GodEyeNamCore
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# ---------------------------------------------------------------------------
# Unit & Real-Time Audio Safety Tests
# ---------------------------------------------------------------------------
if(GODEYE_BUILD_TESTS)
    enable_testing()

    juce_add_console_app(GodEyeTests
        PRODUCT_NAME "GodEyeTests"
    )

    juce_generate_juce_header(GodEyeTests)

    target_sources(GodEyeTests PRIVATE
        ${GODEYE_CORE_SOURCES}
        tests/DspTests.h
        tests/DspTests.cpp
        tests/RealtimeAllocTests.cpp
    )

    target_include_directories(GodEyeTests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/source"
    )

    target_compile_definitions(GodEyeTests PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JucePlugin_Name="GodEye"
        JucePlugin_IsSynth=0
        JucePlugin_WantsMidiInput=1
        JucePlugin_ProducesMidiOutput=0
        JucePlugin_IsMidiEffect=0
    )

    target_link_libraries(GodEyeTests
        PRIVATE
            GodEyeAssets
            GodEyeNamCore
            juce::juce_audio_utils
            juce::juce_audio_processors
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )

    if(GODEYE_ENABLE_RTSAN AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        target_compile_options(GodEyeTests PRIVATE -fsanitize=realtime)
        target_link_options(GodEyeTests PRIVATE -fsanitize=realtime)
        target_compile_definitions(GodEyeTests PRIVATE GODEYE_RTSAN=1)
    endif()

    add_test(NAME GodEyeRealtimeAndParamTests COMMAND GodEyeTests)
endif()
