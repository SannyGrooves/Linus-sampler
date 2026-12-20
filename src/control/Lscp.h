#pragma once

#include "control/Sampler.h"

namespace linus
{

/** Executes LinuxSampler Control Protocol (LSCP 1.7) commands against a Sampler (F-27, F-29).
    Implements the in-scope subset listed in docs/LSCP.md. Device commands are accepted with a warning,
    because audio/MIDI devices belong to the host or the standalone app's settings. Message thread only. */
class LscpInterpreter
{
public:
    explicit LscpInterpreter (Sampler& s) : sampler (s) {}

    /** Executes one command line; returns the full response including CRLF line endings. */
    juce::String execute (const juce::String& line);

    /** Runs a script (blank lines and '#' comments ignored). Returns the number of failed commands. */
    int runScript (const juce::String& script, juce::StringArray& errors);

    /** Exports the current state as an LSCP script that re-creates it (F-23). */
    static juce::String exportScript (Sampler& sampler);

    static juce::StringArray tokenize (const juce::String& line);
    static juce::String quote (const juce::String& s);     // '...' with LSCP escapes
    static juce::String unescape (const juce::String& s);

    bool echo = false;     // SET ECHO (per connection)
    bool quitRequested = false;

private:
    juce::String run (const juce::StringArray& t);
    Sampler& sampler;
};

} // namespace linus
