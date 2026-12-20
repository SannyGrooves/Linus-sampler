#pragma once

#include "engine/DiskStreamer.h"
#include "engine/Instrument.h"

#include <cmath>

namespace linus
{

/** AHDSR amplitude envelope with delay. Linear attack, exponential decay/release (-60 dB over the stage time). */
struct Envelope
{
    enum Stage { idle, delay, attack, hold, decay, sustain, release };
    Stage stage = idle;
    float level = 0.0f;
    int counter = 0;
    float attackInc = 0, decayCoef = 0, releaseCoef = 0, sustainLevel = 1;
    int delaySamples = 0, holdSamples = 0;

    static float coefFor (float seconds, double sr) noexcept
    {
        const double n = juce::jmax (1.0, seconds * sr);
        return (float) std::exp (std::log (0.001) / n);
    }

    void start (const Region& r, double sr) noexcept
    {
        delaySamples = (int) (r.egDelay * sr);
        holdSamples = (int) (r.egHold * sr);
        attackInc = 1.0f / (float) juce::jmax (1.0, r.egAttack * sr);
        decayCoef = coefFor (juce::jmax (0.001f, r.egDecay), sr);
        releaseCoef = coefFor (juce::jmax (0.002f, r.egRelease), sr);
        sustainLevel = juce::jlimit (0.0f, 1.0f, r.egSustain);
        level = 0.0f; counter = 0;
        stage = delaySamples > 0 ? delay : attack;
    }

    void noteOff() noexcept { if (stage != idle) stage = release; }

    float next() noexcept
    {
        switch (stage)
        {
            case delay:   if (++counter >= delaySamples) { stage = attack; counter = 0; } return 0.0f;
            case attack:  level += attackInc; if (level >= 1.0f) { level = 1.0f; stage = holdSamples > 0 ? hold : decay; counter = 0; } break;
            case hold:    if (++counter >= holdSamples) stage = decay; break;
            case decay:   level = sustainLevel + (level - sustainLevel) * decayCoef;
                          if (level - sustainLevel < 0.0005f) { level = sustainLevel; stage = sustain; } break;
            case sustain: if (sustainLevel <= 0.0005f) { stage = idle; level = 0.0f; } break;
            case release: level *= releaseCoef; if (level < 0.0002f) { level = 0.0f; stage = idle; } break;
            case idle:    return 0.0f;
        }
        return level;
    }
};

/** Topology-preserving state-variable filter (Simper/Zavalishin). */
struct SvFilter
{
    float g = 0, k = 1, a1 = 0, a2 = 0, a3 = 0;
    float ic1[2] {}, ic2[2] {};
    FilterType type = FilterType::none;

    void setup (FilterType t, float cutoff, float resonanceDb, double sr) noexcept
    {
        type = t;
        if (t == FilterType::none) return;
        const float fc = juce::jlimit (20.0f, (float) (sr * 0.45), cutoff);
        const float q = 0.7071f * std::pow (10.0f, resonanceDb / 20.0f);
        g = std::tan (juce::MathConstants<float>::pi * fc / (float) sr);
        k = 1.0f / juce::jmax (0.1f, q);
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
        ic1[0] = ic1[1] = ic2[0] = ic2[1] = 0.0f;
    }

    float process (float v0, int c) noexcept
    {
        const float v3 = v0 - ic2[c];
        const float v1 = a1 * ic1[c] + a2 * v3;
        const float v2 = ic2[c] + a2 * ic1[c] + a3 * v3;
        ic1[c] = 2.0f * v1 - ic1[c];
        ic2[c] = 2.0f * v2 - ic2[c];
        switch (type)
        {
            case FilterType::lowpass:  return v2;
            case FilterType::highpass: return v0 - k * v1 - v2;
            case FilterType::bandpass: return v1;
            case FilterType::none:     break;
        }
        return v0;
    }
};

/** One playing sample. Preallocated in the engine's voice pool; never allocates. */
struct Voice
{
    enum class State { free, playing, released, fading };

    State state = State::free;
    int channel = -1;
    int note = -1;
    int velocity = 0;
    juce::uint64 startStamp = 0;
    const Region* region = nullptr;
    const Instrument* instrument = nullptr;
    const SampleData* sample = nullptr;

    double pos = 0.0;
    double baseIncrement = 1.0;   // without pitch bend
    float gainL = 1, gainR = 1;
    Envelope env;
    SvFilter filter;
    bool sustained = false;       // note-off arrived while sustain pedal was down
    bool isReleaseTrigger = false;
    bool looping = false;
    juce::int64 loopStart = 0, loopEnd = 0, endFrame = 0;

    float fadeGain = 1.0f, fadeStep = 0.0f;
    int streamSlot = -1;
    bool underrun = false;

    bool isActive() const noexcept { return state != State::free; }
    bool countsTowardLimit() const noexcept { return state == State::playing || state == State::released; }
};

} // namespace linus
