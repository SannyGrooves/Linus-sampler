#include "fx/r3/R3Dsp.h"

#include <algorithm>

namespace linus::fx::r3
{

// ================================================================================================
// Voicings (R3Verb ReverbCore.cpp). Order = R3 "Reverb Type" choices.
// ================================================================================================
static const Voicing kReverbVoicings[kNumReverbTypes] =
{
    { "Small Hall",    0.70f, 250.0f, 4000.0f, 1.00f, 0, 0.0f, 0.0f, 0.0f },
    { "Large Hall",    1.15f, 220.0f, 3500.0f, 1.00f, 1, 0.0f, 0.0f, 0.0f },
    { "Vocal Plate",   0.55f, 300.0f, 6000.0f, 1.10f, 4, 0.0f, 0.0f, 0.0f },
    { "Perc Plate",    0.45f, 350.0f, 7000.0f, 1.10f, 4, 0.0f, 0.0f, 0.0f },
    { "Spring",        0.40f, 400.0f, 3000.0f, 0.80f, 5, 0.0f, 0.8f, 0.0f },
    { "Echo Room",     0.60f, 250.0f, 4500.0f, 0.85f, 0, 0.0f, 0.0f, 0.0f },
    { "Strings",       0.90f, 200.0f, 5000.0f, 1.05f, 6, 0.0f, 0.0f, 0.0f },
    { "Snare",         0.65f, 300.0f, 5000.0f, 0.95f, 0, 0.0f, 0.0f, 0.0f },
    { "Reverb Flange", 0.90f, 250.0f, 4000.0f, 1.00f, 1, 0.0f, 0.0f, 0.7f },
};

const Voicing& reverbVoicing (int i) { return kReverbVoicings[juce::jlimit (0, kNumReverbTypes - 1, i)]; }

juce::StringArray reverbTypeNames()
{
    juce::StringArray s;
    for (auto& v : kReverbVoicings) s.add (v.name);
    return s;
}

// ================================================================================================
// ReverbCore (8-line FDN)
// ================================================================================================
static constexpr float kBaseMs[8]   = { 31.7f, 37.1f, 41.3f, 47.9f, 53.3f, 59.9f, 67.1f, 73.7f };
static constexpr float kInDiffMs[4] = { 4.71f, 3.59f, 12.73f, 9.31f };
static constexpr float kMaxLineMs   = 200.0f;

void ReverbCore::prepare (double sampleRate)
{
    fs = sampleRate;
    const int maxLine = (int) msToSamples (kMaxLineMs + 40.0f, fs);
    for (auto& l : lines) l.prepare (maxLine);
    for (auto& a : inputDiff) a.prepare ((int) msToSamples (20.0f, fs));
    for (auto& a : loopDiff) a.prepare ((int) msToSamples (12.0f, fs));
    for (auto& a : chirp) a.prepare ((int) msToSamples (4.0f, fs));
    flangeLine.prepare ((int) msToSamples (30.0f, fs));
    for (int i = 0; i < 6; ++i) { chirp[(size_t) i].setDelay (msToSamples (0.7f + 0.37f * (float) i, fs)); chirp[(size_t) i].setGain (0.6f); }
    for (int i = 0; i < N; ++i) loopDiff[(size_t) i].setDelay (msToSamples (2.3f + 0.71f * (float) i, fs));
    flangeLfo.setRate (0.25f, fs);
    reset();
}

void ReverbCore::reset()
{
    for (auto& l : lines) l.reset();
    for (auto& a : inputDiff) a.reset();
    for (auto& a : loopDiff) a.reset();
    for (auto& a : chirp) a.reset();
    for (auto& f : lpLo) f.reset();
    for (auto& f : lpHi) f.reset();
    flangeLine.reset();
    state.fill (0.0f);
}

void ReverbCore::configure (const Settings& s)
{
    const Voicing& v = s.voicing != nullptr ? *s.voicing : reverbVoicing (1);

    for (int i = 0; i < N; ++i)
    {
        const float ms = juce::jlimit (3.0f, kMaxLineMs, kBaseMs[i] * v.sizeScale);
        lineLen[(size_t) i] = msToSamples (ms, fs);

        const float rtMid = juce::jmax (0.05f, s.rt60);
        const float rtHi  = juce::jmax (0.05f, rtMid * s.hiRatio);
        const float rtLo  = juce::jmax (0.05f, rtMid * s.loRatio);
        const float L = lineLen[(size_t) i];
        auto g = [this, L] (float rt) { return std::pow (10.0f, -3.0f * L / (rt * (float) fs)); };
        gMid[(size_t) i] = g (rtMid);
        gHi[(size_t) i]  = g (rtHi);
        gLo[(size_t) i]  = juce::jmin (0.9995f, g (rtLo));
        lpLo[(size_t) i].setCutoff (v.loXover, fs);
        lpHi[(size_t) i].setCutoff (v.hiXover, fs);
    }

    const float diff = juce::jlimit (0.0f, 1.0f, s.diffusion / 10.0f) * v.diffScale;
    for (int i = 0; i < 4; ++i)
    {
        inputDiff[(size_t) i].setDelay (msToSamples (kInDiffMs[i] * (0.6f + 0.4f * v.sizeScale), fs));
        inputDiff[(size_t) i].setGain (0.15f + 0.6f * juce::jmin (1.0f, diff));
    }

    const float dens = juce::jlimit (0.0f, 1.0f, s.density / 100.0f);
    for (auto& a : loopDiff) a.setGain (0.55f * dens);

    lfo.setRate (juce::jlimit (0.05f, 40.0f, s.modFreq), fs);
    modExcursion = msToSamples (juce::jlimit (0.0f, 1.0f, s.modDepth / 100.0f) * juce::jlimit (0.1f, 30.0f, s.modDelayMs) * 0.1f, fs);
    chirpAmt  = v.springChirp;
    flangeAmt = v.flangeAmount;
}

void ReverbCore::process (float in, float& outL, float& outR) noexcept
{
    // Input diffusion (+ optional spring dispersion)
    float x = in;
    for (auto& a : inputDiff) x = a.process (x);
    if (chirpAmt > 0.0f)
    {
        float c = x;
        for (auto& a : chirp) c = a.process (c);
        x = x + chirpAmt * (c - x);
    }

    // Read lines (4 of them modulated)
    std::array<float, N> r {};
    for (int i = 0; i < N; ++i)
    {
        float d = lineLen[(size_t) i];
        if ((i & 1) == 0 && modExcursion > 0.0f)
            d += modExcursion * (1.0f + lfo.sineAt (0.25f * (float) (i >> 1)));
        r[(size_t) i] = lines[(size_t) i].read (d);
    }
    lfo.advance();

    // 3-band decay per line: two cascaded first-order shelves (loop gain bounded by max(gLo, gMid) < 1)
    for (int i = 0; i < N; ++i)
    {
        const size_t u = (size_t) i;
        const float gm = juce::jmax (1.0e-6f, gMid[u]);
        const float rLo = gLo[u] / gm, rHi = gHi[u] / gm;
        const float s = r[u];
        const float t = s + (rLo - 1.0f) * lpLo[u].process (s);
        const float w = t + (rHi - 1.0f) * (t - lpHi[u].process (t));
        r[u] = gm * w;
    }

    // Householder mix: y = r - (2/N) * sum(r)
    float sum = 0.0f;
    for (auto v : r) sum += v;
    const float k = sum * (2.0f / (float) N);

    for (int i = 0; i < N; ++i)
    {
        float fb = r[(size_t) i] - k;
        fb = loopDiff[(size_t) i].process (fb);
        const float inGain = (i & 1) ? 0.5f : -0.5f;
        lines[(size_t) i].push (flush (fb + inGain * x));
        state[(size_t) i] = r[(size_t) i];
    }

    // Output taps with alternating signs for decorrelated L/R
    float l  = state[0] - state[2] + state[4] - state[6] + 0.5f * (state[1] - state[5]);
    float rr = state[1] - state[3] + state[5] - state[7] + 0.5f * (state[2] - state[6]);

    if (flangeAmt > 0.0f)
    {
        const float m = 0.5f * (l + rr);
        flangeLine.push (m);
        const float d = msToSamples (2.0f + 1.8f * (1.0f + flangeLfo.sine()), fs);
        flangeLfo.advance();
        const float f = flangeLine.read (d);
        l  += flangeAmt * f;
        rr -= flangeAmt * f;
    }

    outL = 0.6f * l;
    outR = 0.6f * rr;
}

// ================================================================================================
// ERGenerator (built-in patterns only)
// ================================================================================================
namespace
{
struct NormTap { float t, gain, pan; };
using PatternTable = std::array<NormTap, ERGenerator::maxTaps>;

PatternTable makePattern (int which)
{
    PatternTable p {};
    Rng rng ((uint32_t) (1234 + which * 7919));
    for (int i = 0; i < ERGenerator::maxTaps; ++i)
    {
        const float u = (float) (i + 1) / (float) ERGenerator::maxTaps;
        float t = u, g = 1.0f - 0.7f * u, pan = (i & 1) ? 1.0f : -1.0f;
        pan *= 0.3f + 0.7f * rng.next();
        switch (which)
        {
            case 0: t = std::pow (u, 1.2f) * 0.5f; g = 1.0f - 0.8f * u; break;                      // Small Hall
            case 1: t = std::pow (u, 1.4f);         g = 1.0f - 0.6f * u; break;                      // Large Hall
            case 2: t = rng.next();                 g = 0.3f + 0.7f * rng.next(); pan = rng.next() * 2 - 1; break; // Random
            case 3: t = u;                          g = 0.1f + 0.9f * u; break;                      // Reverse
            case 4: t = std::pow (u, 2.0f) * 0.6f; g = 1.0f - 0.5f * u; break;                      // Plate
            case 5: t = 0.08f * (float) (i / 4) + 0.01f * (float) (i % 4); g = 1.0f - 0.6f * u; break; // Spring
            case 6: t = 0.1f + 0.9f * u;            g = 0.8f - 0.4f * u; break;                      // Strings
            default: break;
        }
        t *= 0.9f + 0.2f * rng.next();
        p[(size_t) i] = { juce::jlimit (0.0f, 1.0f, t), g, pan };
    }
    return p;
}

const PatternTable& builtinPattern (int which)
{
    static const std::array<PatternTable, 7> tables = []
    {
        std::array<PatternTable, 7> t {};
        for (int i = 0; i < 7; ++i) t[(size_t) i] = makePattern (i);
        return t;
    }();
    return tables[(size_t) juce::jlimit (0, 6, which)];
}
} // namespace

void ERGenerator::prepare (double sampleRate)
{
    fs = sampleRate;
    builtinPattern (0);   // build the static pattern tables here, not on the audio thread
    line.prepare ((int) msToSamples (1300.0f, fs));
    apL.prepare ((int) msToSamples (10.0f, fs));
    apR.prepare ((int) msToSamples (10.0f, fs));
    apL.setDelay (msToSamples (3.7f, fs));
    apR.setDelay (msToSamples (5.3f, fs));
    reset();
}

void ERGenerator::reset() { line.reset(); apL.reset(); apR.reset(); }

void ERGenerator::configure (const Settings& s)
{
    const int n = juce::jlimit (1, maxTaps, s.number);
    const float spread = juce::jlimit (0.0f, 1.0f, 0.3f + 0.07f * s.diffusion);
    const float liveDecay = (1.0f - juce::jlimit (0.0f, 10.0f, s.liveness) / 10.0f) * 3.0f;
    const float maxDelay = (float) line.capacity() - 2.0f;
    const auto& pat = builtinPattern (s.pattern);
    const float spanMs = juce::jlimit (0.1f, 25.0f, s.roomSize) * 40.0f;

    activeTaps = 0;
    for (int i = 0; i < n; ++i)
    {
        const auto& t = pat[(size_t) i];
        const float gain = t.gain * std::pow (10.0f, -liveDecay * t.t);
        float gl, gr;
        panGains (t.pan * spread, gl, gr);
        tapDelay[(size_t) activeTaps] = juce::jlimit (1.0f, maxDelay, msToSamples (s.iniDelayMs + t.t * spanMs, fs));
        tapGainL[(size_t) activeTaps] = gain * gl;
        tapGainR[(size_t) activeTaps] = gain * gr;
        ++activeTaps;
    }
    const float norm = 1.4f / std::sqrt ((float) juce::jmax (1, activeTaps));
    for (int i = 0; i < activeTaps; ++i) { tapGainL[(size_t) i] *= norm; tapGainR[(size_t) i] *= norm; }

    smear = juce::jlimit (0.0f, 1.0f, s.density / 100.0f);
    apL.setGain (0.6f * smear);
    apR.setGain (-0.6f * smear);
}

void ERGenerator::process (float in, float& outL, float& outR) noexcept
{
    line.push (in);
    float l = 0.0f, r = 0.0f;
    for (int i = 0; i < activeTaps; ++i)
    {
        const float v = line.read (tapDelay[(size_t) i]);
        l += v * tapGainL[(size_t) i];
        r += v * tapGainR[(size_t) i];
    }
    if (smear > 0.0f)
    {
        l = l + smear * (apL.process (l) - l);
        r = r + smear * (apR.process (r) - r);
    }
    outL = l;
    outR = r;
}

// ================================================================================================
// R3Reverb ("REV" path of R3Verb's PrimaryEngine)
// ================================================================================================
void R3Reverb::prepare (double sampleRate)
{
    fs = sampleRate;
    preDelay.prepare ((int) msToSamples (210.0f, fs));
    erRevDelay.prepare ((int) msToSamples (110.0f, fs));
    core.prepare (fs);
    er.prepare (fs);
    reset();
}

void R3Reverb::reset()
{
    preDelay.reset(); erRevDelay.reset();
    core.reset(); er.reset();
    for (auto* f : { &hpL, &hpR, &lpL, &lpR }) f->reset();
}

void R3Reverb::configure (const Settings& s)
{
    const auto& v = reverbVoicing (s.type);

    ReverbCore::Settings cs;
    cs.rt60 = s.rt60;
    cs.hiRatio = s.hiRatio;
    cs.loRatio = s.loRatio;
    cs.diffusion = s.diffusion;
    cs.density = s.density;
    cs.modFreq = s.modFreq;
    cs.modDepth = s.modDepth;
    cs.modDelayMs = 5.0f;
    cs.voicing = &v;
    core.configure (cs);

    ERGenerator::Settings es;
    es.pattern = (int) v.erPattern;
    es.iniDelayMs = 0.1f;
    es.liveness = s.liveness;
    es.roomSize = 4.0f * v.sizeScale;
    es.diffusion = s.diffusion;
    es.number = 24;
    es.density = s.density;
    er.configure (es);

    preDelaySamples = msToSamples (juce::jlimit (0.1f, 200.0f, s.preDelayMs), fs);
    erRevSamples = msToSamples (juce::jlimit (0.1f, 100.0f, s.erRevDelayMs), fs);
    revShare = juce::jlimit (0.0f, 1.0f, s.erRevBalance);

    auto setFilter = [this] (Biquad& f, Biquad::Type t, float hz, bool thru) { if (thru) f.setBypass(); else f.set (t, fs, hz, 0.707f); };
    const bool hpThru = s.lowCutHz < 40.0f, lpThru = s.highCutHz >= 20000.0f;
    setFilter (hpL, Biquad::Type::HighPass, s.lowCutHz, hpThru);
    setFilter (hpR, Biquad::Type::HighPass, s.lowCutHz, hpThru);
    setFilter (lpL, Biquad::Type::LowPass, s.highCutHz, lpThru);
    setFilter (lpR, Biquad::Type::LowPass, s.highCutHz, lpThru);
}

void R3Reverb::process (float in, float& outL, float& outR) noexcept
{
    preDelay.push (in);
    const float xd = preDelay.read (preDelaySamples);
    float el, erR, tl, tr;
    er.process (xd, el, erR);
    erRevDelay.push (xd);
    core.process (erRevDelay.read (erRevSamples), tl, tr);
    const float l = (1.0f - revShare) * el + revShare * tl;
    const float r = (1.0f - revShare) * erR + revShare * tr;
    outL = lpL.process (hpL.process (l));
    outR = lpR.process (hpR.process (r));
}

} // namespace linus::fx::r3
