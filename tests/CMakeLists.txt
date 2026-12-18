FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG        v3.16.1
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(Catch2)

add_executable(LinusTests
    support/AllocGuard.cpp
    unit/AllocGuardTests.cpp
    unit/ProcessorTests.cpp)

target_include_directories(LinusTests PRIVATE . ${CMAKE_SOURCE_DIR}/src)

# Link the plugin's shared-code target so tests exercise the real processor.
target_link_libraries(LinusTests PRIVATE
    LinusSampler
    juce::juce_audio_utils
    juce::juce_recommended_config_flags
    linus_warnings
    Catch2::Catch2WithMain)

include(Catch)
catch_discover_tests(LinusTests DISCOVERY_MODE PRE_TEST)
