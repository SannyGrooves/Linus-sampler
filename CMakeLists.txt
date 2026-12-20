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
option(LINUS_LTO "Link-time optimisation for release builds (slower builds, smaller binaries)" OFF)
option(ENABLE_LSCP_SERVER "Build in the optional LSCP network server (F-27); it is still off at run time until the user enables it" OFF)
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

file(GLOB_RECURSE LINUS_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/*.h)
target_sources(LinusSampler PRIVATE ${LINUS_SOURCES})

# Fonts used by the editor (Archivo + DSEG14, SIL Open Font License)
juce_add_binary_data(LinusAssets SOURCES
    assets/fonts/Archivo-Regular.ttf
    assets/fonts/Archivo-SemiBold.ttf
    assets/fonts/Archivo-ExtraBoldExpanded.ttf
    assets/fonts/DSEG14Classic-Regular.ttf)
set_target_properties(LinusAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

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
        LINUS_NUM_AUX_STEREO=${LINUS_NUM_AUX_STEREO})

# Build options that only a few files need live in a generated header, so changing them doesn't rebuild JUCE.
if(ENABLE_LSCP_SERVER)
    set(LINUS_ENABLE_LSCP_SERVER_VALUE 1)
else()
    set(LINUS_ENABLE_LSCP_SERVER_VALUE 0)
endif()
configure_file(cmake/LinusConfig.h.in "${CMAKE_CURRENT_BINARY_DIR}/generated/LinusConfig.h" @ONLY)
target_include_directories(LinusSampler PUBLIC "${CMAKE_CURRENT_BINARY_DIR}/generated")

# Linux builds can also talk to JACK (libjack is loaded at run time, so there is no build dependency).
if(UNIX AND NOT APPLE)
    target_compile_definitions(LinusSampler PUBLIC JUCE_JACK=1)
endif()

target_link_libraries(LinusSampler
    PRIVATE
        LinusAssets
    PUBLIC
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        linus_warnings)
if (LINUS_LTO)
    target_link_libraries(LinusSampler PUBLIC juce::juce_recommended_lto_flags)
endif()

# ---------------------------------------------------------------------------
# Offline renderer (instrument + MIDI file -> WAV), used for golden tests and benchmarks
# ---------------------------------------------------------------------------
juce_add_console_app(LinusRender PRODUCT_NAME "linus-render")
target_sources(LinusRender PRIVATE tools/render-cli/main.cpp)
target_link_libraries(LinusRender PRIVATE LinusSampler juce::juce_recommended_config_flags linus_warnings)

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if (BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
