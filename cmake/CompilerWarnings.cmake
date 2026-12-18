# Project-wide warning flags, applied to our own targets only (not JUCE).
add_library(linus_warnings INTERFACE)

if (MSVC)
    target_compile_options(linus_warnings INTERFACE /W4 /permissive- /utf-8 /bigobj)
else()
    # C++-only flags are guarded so C sources (JUCE) don't emit "not valid for C" notes.
    # -Wdouble-promotion is left out: JUCE's own headers trigger it heavily.
    target_compile_options(linus_warnings INTERFACE
        -Wall -Wextra -Wshadow -Wcast-align -Wunused -Wnull-dereference -Wformat=2
        $<$<COMPILE_LANGUAGE:CXX>:-Wnon-virtual-dtor -Woverloaded-virtual>)
endif()
