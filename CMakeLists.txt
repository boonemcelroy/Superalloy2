# ==============================================================================
#  Superalloy 2 — CMakeLists.txt
#  Windows (VS2026), macOS (Xcode) and Linux. VST3 always; AAX when the AAX SDK
#  path is supplied:  -DWAVRELY_AAX_SDK=C:/SDKs/aax-sdk-2-x-x
#  JUCE: uses -DWAVRELY_JUCE_DIR=<path to JUCE checkout> if given, otherwise
#  fetches JUCE 9.0.6 from GitHub.
#  Loads side by side with Superalloy 1: its own plugin code (Sal2), bundle ID
#  and product name.
# ==============================================================================
cmake_minimum_required (VERSION 3.22)

if (APPLE)
    # Defaults only: a value given on the command line wins.
    set (CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures")
    set (CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
endif ()

project (Superalloy2 VERSION 0.2.0 LANGUAGES C CXX)

set (CMAKE_CXX_STANDARD 20)
set (CMAKE_CXX_STANDARD_REQUIRED ON)
set (CMAKE_CXX_EXTENSIONS OFF)

set (WAVRELY_JUCE_DIR "" CACHE PATH "Path to a JUCE checkout (optional)")
set (WAVRELY_AAX_SDK  "" CACHE PATH "Path to the Avid AAX SDK (optional)")
option (WAVRELY_BUILD_VERIFY "Build the verifySuperalloy2 harness" ON)
option (WAVRELY_BUILD_HOSTCHECK "Build the VST3 host check tool" OFF)

if (WAVRELY_JUCE_DIR)
    add_subdirectory ("${WAVRELY_JUCE_DIR}" JUCE EXCLUDE_FROM_ALL)
else ()
    include (FetchContent)
    FetchContent_Declare (JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        9.0.6
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable (JUCE)
endif ()

set (WAVRELY_FORMATS VST3)
if (APPLE)
    # Audio Unit for Logic Pro and other AU-only hosts (same processor, same DSP).
    list (APPEND WAVRELY_FORMATS AU)
endif ()
if (WAVRELY_AAX_SDK)
    juce_set_aax_sdk_path ("${WAVRELY_AAX_SDK}")
    list (APPEND WAVRELY_FORMATS AAX)
endif ()

juce_add_plugin (Superalloy2
    COMPANY_NAME               "wavRely Mastering Systems"
    COMPANY_WEBSITE            ""
    BUNDLE_ID                  com.wavrely.superalloy2
    PLUGIN_MANUFACTURER_CODE   Wvry
    PLUGIN_CODE                Sal2
    PRODUCT_NAME               "Superalloy 2"
    DESCRIPTION                "Field-effect transformer: 1:10 step-up, metal windings gated below, at or past magnetic onset"
    VERSION                    0.2.0
    FORMATS                    ${WAVRELY_FORMATS}
    IS_SYNTH                   FALSE
    NEEDS_MIDI_INPUT           FALSE
    NEEDS_MIDI_OUTPUT          FALSE
    IS_MIDI_EFFECT             FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD    FALSE
    VST3_CATEGORIES            Fx Mastering
    AU_MAIN_TYPE               kAudioUnitType_Effect
    AAX_CATEGORY               AAX_ePlugInCategory_Harmonic)

target_sources (Superalloy2 PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/TransformerEngine.cpp)

target_include_directories (Superalloy2 PRIVATE Source)

target_compile_definitions (Superalloy2 PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries (Superalloy2
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_basics
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Bit-exact, IEEE-strict maths: never fast-math in the DSP.
if (MSVC)
    target_compile_options (Superalloy2 PRIVATE /fp:precise /utf-8)
else ()
    target_compile_options (Superalloy2 PRIVATE -fno-fast-math -ffp-contract=off)
endif ()

# ------------------------------------------------------------------ harness
if (WAVRELY_BUILD_VERIFY)
    find_package (Threads REQUIRED)
    add_executable (verifySuperalloy2 tools/verifySuperalloy2.cpp Source/TransformerEngine.cpp)
    target_include_directories (verifySuperalloy2 PRIVATE Source tools)
    target_link_libraries (verifySuperalloy2 PRIVATE Threads::Threads)
    if (MSVC)
        target_compile_options (verifySuperalloy2 PRIVATE /O2 /fp:precise /utf-8)
    else ()
        target_compile_options (verifySuperalloy2 PRIVATE -O3 -fno-fast-math -ffp-contract=off)
    endif ()
endif ()

# ---------------------------------------------------- host check (end-to-end)
if (WAVRELY_BUILD_HOSTCHECK)
    juce_add_console_app (hostcheckSuperalloy2 PRODUCT_NAME "hostcheckSuperalloy2")
    target_sources (hostcheckSuperalloy2 PRIVATE tools/hostcheckSuperalloy2.cpp)
    target_include_directories (hostcheckSuperalloy2 PRIVATE tools)
    target_compile_definitions (hostcheckSuperalloy2 PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries (hostcheckSuperalloy2 PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_extra)
    if (MSVC)
        target_compile_options (hostcheckSuperalloy2 PRIVATE /utf-8)
    endif ()
endif ()

# ------------------------------------------------------------- GUI snapshot
option (WAVRELY_BUILD_SNAPSHOT "Build the off-screen GUI snapshot tool" OFF)
if (WAVRELY_BUILD_SNAPSHOT)
    juce_add_console_app (snapshotSuperalloy2 PRODUCT_NAME "snapshotSuperalloy2")
    target_sources (snapshotSuperalloy2 PRIVATE tools/snapshotSuperalloy2.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/TransformerEngine.cpp)
    target_include_directories (snapshotSuperalloy2 PRIVATE Source)
    target_compile_definitions (snapshotSuperalloy2 PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Build_Standalone=0)
    target_link_libraries (snapshotSuperalloy2 PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_basics juce::juce_dsp)
    if (MSVC)
        target_compile_options (snapshotSuperalloy2 PRIVATE /fp:precise /utf-8)
    else ()
        target_compile_options (snapshotSuperalloy2 PRIVATE -fno-fast-math -ffp-contract=off)
    endif ()
endif ()

# ------------------------------------------------------- analyser suite
# measureSuperalloy2 (frequency response), analyzeSuperalloy2 (THD, level,
# IMD, step, null) and dumpSuperalloy2 (raw regression render) run the real
# plugin processor; tools/plotAnalysis2.py draws the graphs.
option (WAVRELY_BUILD_MEASURE "Build the measurement and analysis tools" OFF)
if (WAVRELY_BUILD_MEASURE)
    foreach (tool measureSuperalloy2 analyzeSuperalloy2 dumpSuperalloy2)
        juce_add_console_app (${tool} PRODUCT_NAME "${tool}")
        target_sources (${tool} PRIVATE tools/${tool}.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/TransformerEngine.cpp)
        target_include_directories (${tool} PRIVATE Source tools)
        target_compile_definitions (${tool} PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Build_Standalone=0)
        target_link_libraries (${tool} PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_basics juce::juce_dsp)
        if (MSVC)
            target_compile_options (${tool} PRIVATE /fp:precise /utf-8)
        else ()
            target_compile_options (${tool} PRIVATE -fno-fast-math -ffp-contract=off)
        endif ()
    endforeach ()
endif ()
