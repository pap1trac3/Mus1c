cmake_minimum_required(VERSION 3.22)

project(KaliqueVocalLab VERSION 0.8.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(KVL_COPY_PLUGIN_AFTER_BUILD "Copy the built plug-in into the system VST3/AU folder" ON)

include(FetchContent)

# ---------------------------------------------------------------------------
# JUCE 7.0.12
#
# A local checkout wins when -DJUCE_DIR=/path/to/JUCE points at one, so a
# machine that already has JUCE does not re-download it.
# ---------------------------------------------------------------------------
set(KVL_JUCE_TAG "7.0.12" CACHE STRING "JUCE release tag used by FetchContent")

if(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    message(STATUS "KaliqueVocalLab: using local JUCE at ${JUCE_DIR}")
    add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
else()
    message(STATUS "KaliqueVocalLab: fetching JUCE ${KVL_JUCE_TAG}")
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        ${KVL_JUCE_TAG}
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# ---------------------------------------------------------------------------
# Rubber Band Library - the pitch engine
#
# Rubber Band ships a Meson build and no CMakeLists, but it also ships
# single/RubberBandSingle.cpp, a single translation unit specifically for
# embedding it in another project's build. That is what is used here: the
# source is populated but not added as a subdirectory, and one static
# library is built from that file.
#
# LICENCE: Rubber Band is GPLv2-or-later OR a commercial licence from
# Particular Programs Ltd. Linking it makes this plug-in a derived work. If
# you intend to distribute Kalique Vocal Lab without releasing its source
# under the GPL you must buy a commercial licence first. See README.md.
# ---------------------------------------------------------------------------
set(KVL_RUBBERBAND_TAG "v3.3.0" CACHE STRING "Rubber Band release tag")

if(POLICY CMP0169)
    cmake_policy(SET CMP0169 OLD)   # keep the single-argument FetchContent_Populate
endif()

FetchContent_Declare(rubberband
    GIT_REPOSITORY https://github.com/breakfastquay/rubberband.git
    GIT_TAG        ${KVL_RUBBERBAND_TAG}
    GIT_SHALLOW    TRUE)

FetchContent_GetProperties(rubberband)
if(NOT rubberband_POPULATED)
    message(STATUS "KaliqueVocalLab: fetching Rubber Band ${KVL_RUBBERBAND_TAG}")
    FetchContent_Populate(rubberband)
endif()

if(EXISTS "${rubberband_SOURCE_DIR}/single/RubberBandSingle.cpp")
    add_library(kvl_rubberband STATIC "${rubberband_SOURCE_DIR}/single/RubberBandSingle.cpp")
    target_include_directories(kvl_rubberband PUBLIC "${rubberband_SOURCE_DIR}")
    set_target_properties(kvl_rubberband PROPERTIES
        POSITION_INDEPENDENT_CODE ON
        CXX_STANDARD 17)

    if(UNIX)
        find_package(Threads REQUIRED)
        target_link_libraries(kvl_rubberband PUBLIC Threads::Threads)
    endif()

    # Rubber Band's own sources are not warning-clean and are not ours to fix.
    if(MSVC)
        target_compile_options(kvl_rubberband PRIVATE /W0)
    else()
        target_compile_options(kvl_rubberband PRIVATE -w)
    endif()

    set(KVL_HAVE_PITCH_ENGINE ON)
    message(STATUS "KaliqueVocalLab: pitch engine = Rubber Band (single-TU build)")
else()
    set(KVL_HAVE_PITCH_ENGINE OFF)
    message(FATAL_ERROR
        "Rubber Band was fetched but single/RubberBandSingle.cpp is missing. "
        "The plug-in will not ship a fake pitch corrector - fix the fetch or "
        "pin a different KVL_RUBBERBAND_TAG.")
endif()

# ---------------------------------------------------------------------------
# The plug-in
# ---------------------------------------------------------------------------
set(KVL_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND KVL_FORMATS AU)
endif()
message(STATUS "KaliqueVocalLab: building formats: ${KVL_FORMATS}")

juce_add_plugin(KaliqueVocalLab
    COMPANY_NAME                "Kalique"
    BUNDLE_ID                   "com.kalique.kaliquevocallab"
    PLUGIN_MANUFACTURER_CODE    Kali
    PLUGIN_CODE                 KvL1
    PRODUCT_NAME                "Kalique Vocal Lab"
    FORMATS                     ${KVL_FORMATS}
    VST3_CATEGORIES             Fx Pitch Shift EQ Dynamics
    AU_MAIN_TYPE                kAudioUnitType_Effect
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD     ${KVL_COPY_PLUGIN_AFTER_BUILD})

juce_generate_juce_header(KaliqueVocalLab)

# presets.json is the source of truth and is embedded in the binary, so the
# plug-in still has all 36 presets when the file is not on disk.
#
# The two typefaces are embedded for the same reason: a plug-in cannot rely
# on a font being installed on someone else's machine, and a silent fallback
# to the system sans would quietly undo the interface design. Both are SIL
# OFL 1.1 and their licences ship in Assets/ beside them.
juce_add_binary_data(KaliqueVocalLabData SOURCES
    presets.json
    Assets/SpaceGrotesk-Bold.otf
    Assets/Inter-Regular.otf)
set_target_properties(KaliqueVocalLabData PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources(KaliqueVocalLab PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Presets.cpp
    Source/PitchCorrector.cpp
    Source/VocalChain.cpp
    Source/MultiVoiceChorus.cpp
    Source/UI/Theme.cpp
    Source/UI/ClassicView.cpp
    Source/UI/LiquidView.cpp
    Source/UI/LiquidOrb.cpp
    Source/UI/PresetBubbles.cpp
    Source/UI/SmallOrb.cpp
    Source/UI/MinimalSlider.cpp
    Source/UI/LookAndFeel.cpp
    Source/UI/Meters.cpp
    Source/UI/EQCurve.cpp
    Source/UI/Controls.cpp)

target_include_directories(KaliqueVocalLab PRIVATE Source)

target_compile_definitions(KaliqueVocalLab PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1)

target_link_libraries(KaliqueVocalLab
    PRIVATE
        KaliqueVocalLabData
        kvl_rubberband
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

# Warnings on our own code only. JUCE's modules and Rubber Band are not
# -Wpedantic-clean and are not ours to patch, so -Werror is deliberately not
# set: it would make the build fragile against a dependency bump rather than
# against our own mistakes.
if(MSVC)
    target_compile_options(KaliqueVocalLab PRIVATE /W4)
    target_compile_options(KaliqueVocalLab PRIVATE $<$<CONFIG:Release>:/O2>)
else()
    target_compile_options(KaliqueVocalLab PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(KaliqueVocalLab PRIVATE $<$<CONFIG:Release>:-O3>)
endif()

# ---------------------------------------------------------------------------
# Offline verification harness
#
# A console app linked against the plug-in's shared code, so it exercises the
# real processor rather than a copy of the DSP: anything it proves is true of
# the thing that ships.
# ---------------------------------------------------------------------------
option(KVL_BUILD_TESTS "Build the offline verification harness" ON)

if(KVL_BUILD_TESTS)
    juce_add_console_app(KaliqueVocalLabVerify PRODUCT_NAME "KaliqueVocalLabVerify")
    juce_generate_juce_header(KaliqueVocalLabVerify)

    target_sources(KaliqueVocalLabVerify PRIVATE Tests/Verify.cpp)
    target_include_directories(KaliqueVocalLabVerify PRIVATE Source)

    target_link_libraries(KaliqueVocalLabVerify
        PRIVATE
            KaliqueVocalLab
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags)
endif()
