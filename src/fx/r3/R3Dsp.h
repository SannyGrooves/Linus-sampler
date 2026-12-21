#pragma once

// Reverb core ported from R3Verb (VSTProject/R3Verb/source/dsp): DspUtils.h, ReverbCore.*, ERGenerator.*.
// Only the "REV" primary type is used here (early reflections + 8-line FDN tank + output filters), which is
// the part that makes the R3 sound. The program manager, MIDI tables, compound FX types and the hardware-style
// GUI of the plugin are not part of the sampler.
// Real-time rules: prepare() allocates, everything else (configure / process) is allocation-free.

#include <juce_core/juce_core.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace linus::fx::r3
{
constexpr float kPi    = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

inline float msToSamples (float ms, double fs) noexcept { return (float) (ms * 0.001 * fs); }
inline float flush (float x) noexcept { return std::abs (x) < 1.0e-20f ? 0.0f : x; }

/** Circular delay line with linear-interpolated fractional reads. */
class DelayLine
{
public:
    void prepare (int maxSamples)
    {
        int size = 1;
        while (size < maxSamples + 4) size <<= 1;
        buffer.assign ((size_t) size, 0.0f);
        mask = size - 1;
        writePos = 0;
    }
    void reset() noexcept { std::fill (buffer.begin(), buffer.end(), 0.0f); writePos = 0; }
    void push (float x) noexcept { buffer[(size_t) writePos] = x; writePos = (writePos + 1) & mask; }
    /** Reads `delay` samples behind the most recently pushed sample (delay >= 1). */
    float read (float delay) const noexcept
    {
        delay = juce::jlimit (1.0f, (float) (mask - 3), delay);
        const float pos = (float) writePos - delay;
        const int i0 = (int) std::floor (pos);
        const float frac = pos - (float) i0;
        const float a = buffer[(size_t) (i0 & mask)];
        const float b = buffer[(size_t) ((i0 + 1) & mask)];
        return a + frac * (b - a);
    }
    int capacity() const noexcept { return mask - 3; }

private:
    std::vector<float> buffer;
    int mask = 0, writePos = 0;
};

class OnePoleLP
{
public:
    void setCutoff (float hz, double fs) noexcept
    {
        hz = juce::jlimit (5.0f, (float) (0.49 * fs), hz);
        a = 1.0f - std::exp (-kTwoPi * hz / (float) fs);
    }
    float process (float x) noexcept { z += a * (x - z); z = flush (z); return z; }
    void reset() noexcept { z = 0.0f; }
private:
    float a = 1.0f, z = 0.0f;
};

/** RBJ biquad (transposed direct form II) used for the reverb output filters. */
class Biquad
{
public:
    enum class Type { LowPass, HighPass };
    void set (Type type, double fs, float freq, float q) noexcept
    {
        freq = juce::jlimit (10.0f, (float) (0.45 * fs), freq);
        const double w0 = 2.0 * juce::MathConstants<double>::pi * freq / fs;
        const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * juce::jmax (0.05f, q));
        double b0, b1, b2;
        if (type == Type::LowPass) { b0 = (1 - cw) / 2; b1 = 1 - cw;    b2 = b0; }
        else                       { b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = b0; }
        const double a0 = 1 + alpha;
        c0 = (float) (b0 / a0); c1 = (float) (b1 / a0); c2 = (float) (b2 / a0);
        d1 = (float) (-2 * cw / a0); d2 = (float) ((1 - alpha) / a0);
        bypass = false;
    }
    void setBypass() noexcept { bypass = true; }
    float process (float x) noexcept
    {
        if (bypass) return x;
        const float y = c0 * x + s1;
        s1 = flush (c1 * x - d1 * y + s2);
        s2 = flush (c2 * x - d2 * y);
        return y;
    }
    void reset() noexcept { s1 = s2 = 0.0f; }
private:
    float c0 = 1, c1 = 0, c2 = 0, d1 = 0, d2 = 0, s1 = 0, s2 = 0;
    bool bypass = true;
};

/** Schroeder all-pass on a delay line. */
class AllPass
{
public:
    void prepare (int maxSamples) { line.prepare (maxSamples); }
    void reset() noexcept { line.reset(); }
    void setDelay (float samples) noexcept { delay = juce::jmax (1.0f, samples); }
    void setGain (float g) noexcept { gain = juce::jlimit (-0.95f, 0.95f, g); }
    float process (float x) noexcept
    {
        const float d = line.read (delay);
        const float v = x + gain * d;
        line.push (flush (v));
        return d - gain * v;
    }
private:
    DelayLine line;
    float delay = 1.0f, gain = 0.5f;
};

class Lfo
{
public:
    void setRate (float hz, double fs) noexcept { inc = hz / (float) fs; }
    float sine() const noexcept { return std::sin (kTwoPi * phase); }
    float sineAt (float offset) const noexcept { return std::sin (kTwoPi * (phase + offset)); }
    void advance() noexcept { phase += inc; phase -= std::floor (phase); }
private:
    float phase = 0.0f, inc = 0.0f;
};

/** Equal-power pan, p in [-1, 1]. */
inline void panGains (float p, float& gl, float& gr) noexcept
{
    const float a = (juce::jlimit (-1.0f, 1.0f, p) + 1.0f) * 0.25f * kPi;
    gl = std::cos (a);
    gr = std::sin (a);
}

/** Deterministic tiny RNG for pattern generation. */
struct Rng
{
    uint32_t s;
    explicit Rng (uint32_t seed) : s (seed ? seed : 0x12345u) {}
    float next() noexcept { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (s & 0xFFFFFF) / (float) 0x1000000; }
};

// ------------------------------------------------------------------------------------------------
/** Tuning data for one reverb voicing (the R3 "Reverb Type"). */
struct Voicing
{
    const char* name;
    float sizeScale;      // multiplies the base FDN line lengths
    float loXover;        // Hz, low band edge for LowRatio
    float hiXover;        // Hz, high band edge for HighRatio
    float diffScale;      // scales the input-diffuser gain
    float erPattern;      // index into ERGenerator built-in patterns
    float erLevel;
    float springChirp;    // 0..1 extra dispersive all-pass amount (Spring)
    float flangeAmount;   // 0..1 in-tank modulated comb (Reverb Flange)
};

constexpr int kNumReverbTypes = 9;
const Voicing& reverbVoicing (int reverbTypeIndex);
juce::StringArray reverbTypeNames();

/** 8-line feedback delay network with 3-band decay, input diffusion and modulation. Mono in, stereo out.
    rt60 is the decay time at 1 kHz; hiRatio / loRatio scale the decay of the high / low band. */
class ReverbCore
{
public:
    struct Settings
    {
        float rt60 = 2.0f, hiRatio = 0.6f, loRatio = 1.0f;
        float diffusion = 8.0f;     // 0..10
        float density = 80.0f;      // 0..100
        float modFreq = 0.8f;       // Hz
        float modDepth = 10.0f;     // %
        float modDelayMs = 5.0f;
        const Voicing* voicing = nullptr;
    };

    void prepare (double sampleRate);
    void reset();
    void configure (const Settings& s);
    void process (float in, float& outL, float& outR) noexcept;

private:
    static constexpr int N = 8;
    double fs = 44100.0;
    std::array<DelayLine, N> lines;
    std::array<float, N> lineLen {}, gLo {}, gMid {}, gHi {}, state {};
    std::array<OnePoleLP, N> lpLo, lpHi;
    std::array<AllPass, 4> inputDiff;
    std::array<AllPass, N> loopDiff;
    std::array<AllPass, 6> chirp;
    Lfo lfo, flangeLfo;
    float modExcursion = 0.0f, chirpAmt = 0.0f, flangeAmt = 0.0f;
    DelayLine flangeLine;
};

/** Tapped-delay early-reflection generator, mono in / stereo out.
    Built-in patterns: 0 Small Hall, 1 Large Hall, 2 Random, 3 Reverse, 4 Plate, 5 Spring, 6 Strings. */
class ERGenerator
{
public:
    static constexpr int maxTaps = 40;
    struct Settings
    {
        int   pattern = 1;
        float iniDelayMs = 10.0f;
        float liveness = 5.0f;     // 0..10
        float roomSize = 3.0f;     // 0.1..25
        float diffusion = 8.0f;    // 0..10
        int   number = 19;         // 1..40
        float density = 80.0f;     // 0..100
    };

    void prepare (double sampleRate);
    void reset();
    void configure (const Settings& s);
    void process (float in, float& outL, float& outR) noexcept;

private:
    double fs = 44100.0;
    DelayLine line;
    std::array<float, maxTaps> tapDelay {}, tapGainL {}, tapGainR {};
    int activeTaps = 0;
    float smear = 0.0f;
    AllPass apL, apR;
};

// ------------------------------------------------------------------------------------------------
/** The R3 "REV" signal path for one mono input: pre-delay -> early reflections, ER->Rev delay -> FDN tank,
    ER/Rev balance, low-cut / high-cut on the reverb output. */
class R3Reverb
{
public:
    struct Settings
    {
        int   type = 1;             // Voicing index (Large Hall)
        float rt60 = 2.5f;          // s
        float preDelayMs = 20.0f;
        float erRevDelayMs = 20.0f;
        float erRevBalance = 0.5f;  // 0 = only early reflections, 1 = only tank
        float hiRatio = 0.6f, loRatio = 1.2f;
        float diffusion = 8.0f, density = 80.0f, liveness = 5.0f;
        float lowCutHz = 20.0f;     // < 40 Hz = thru
        float highCutHz = 20000.0f; // >= 20 kHz = thru
        float modFreq = 0.8f, modDepth = 10.0f;
    };

    void prepare (double sampleRate);
    void reset();
    void configure (const Settings& s);
    void process (float in, float& outL, float& outR) noexcept;

private:
    double fs = 44100.0;
    DelayLine preDelay, erRevDelay;
    ReverbCore core;
    ERGenerator er;
    Biquad hpL, hpR, lpL, lpR;
    float preDelaySamples = 1.0f, erRevSamples = 1.0f, revShare = 0.5f;
};

} // namespace linus::fx::r3
