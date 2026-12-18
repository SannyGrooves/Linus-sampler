cmake_minimum_required(VERSION 3.25)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" LINUS_VERSION LIMIT_COUNT 1)
project(LinusSampler VERSION ${LINUS_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if (MSVC)
    # Static runtime so the plugin and exe don't depend on the VC++ redistributable
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# ---------------------------------------------------------------------------
# Options
# ---------------------------------------------------------------------------
set(PRODUCT_NAME "Linus Sampler" CACHE STRING "Product name shown to users")
option(BUILD_TESTS "Build unit/integration tests" ON)
option(ENABLE_LSCP_SERVER "Build the optional LSCP-compatible TCP server (F-27)" OFF)
set(ASIO_SDK_DIR "" CACHE PATH "Path to the Steinberg ASIO SDK (enables ASIO in the standalone app)")
set(LINUS_NUM_AUX_STEREO 7 CACHE STRING "Number of auxiliary stereo output buses")

# ---------------------------------------------------------------------------
# Dependencies (pinned)
# ---------------------------------------------------------------------------
include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

FetchContent_Declare(juce
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.15
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(juce)

include(cmake/CompilerWarnings.cmake)

# ---------------------------------------------------------------------------
# Plugin + standalone
# ---------------------------------------------------------------------------
juce_add_plugin(LinusSampler
    PRODUCT_NAME            "${PRODUCT_NAME}"
    VERSION                 "${LINUS_VERSION}"
    COMPANY_NAME            "SannyGrooves"
    COMPANY_WEBSITE         "https://github.com/SannyGrooves/linus-sampler"
    BUNDLE_ID               "com.sannygrooves.linussampler"
    PLUGIN_MANUFACTURER_CODE Sgrv
    PLUGIN_CODE             Lnsm
    FORMATS                 VST3 Standalone
    IS_SYNTH                TRUE
    NEEDS_MIDI_INPUT        TRUE
    NEEDS_MIDI_OUTPUT       FALSE
    IS_MIDI_EFFECT          FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES         Instrument Sampler
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(LinusSampler PRIVATE
    src/plugin/PluginProcessor.cpp
    src/plugin/PluginEditor.cpp)

target_include_directories(LinusSampler PUBLIC src)

set(LINUS_ASIO 0)
if (ASIO_SDK_DIR)
    if (EXISTS "${ASIO_SDK_DIR}/common/iasiodrv.h")
        set(LINUS_ASIO 1)
        target_include_directories(LinusSampler PRIVATE "${ASIO_SDK_DIR}/common")
        message(STATUS "ASIO enabled from ${ASIO_SDK_DIR}")
    else()
        message(WARNING "ASIO_SDK_DIR set but common/iasiodrv.h not found; building without ASIO")
    endif()
endif()

target_compile_definitions(LinusSampler
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_ASIO=${LINUS_ASIO}
        LINUS_NUM_AUX_STEREO=${LINUS_NUM_AUX_STEREO}
        LINUS_ENABLE_LSCP_SERVER=$<BOOL:${ENABLE_LSCP_SERVER}>)

target_link_libraries(LinusSampler
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        linus_warnings)

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if (BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
