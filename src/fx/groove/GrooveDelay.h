#pragma once

// Dynamic Groove Delay core ported from VSTProject/delay-plugin/Old-stable-build/Source:
// DelayEngine.*, ModGenerator.h, EnvelopeDetector.h, Smoother.h (all JUCE-free in the original too).
// Changes for the sampler: the feedback filters take Hz instead of the panel's 0..99 steps, each modulation
// generator can be switched off on its own, and the panel / program / SPEC code is not part of it.
// Real-time rules: prepare() allocates, process() does not.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace linus::fx::groove
{

/** Linear ramp smoother. */
class LinearSmoother
{
public:
    void reset (double sampleRate, double rampSeconds) { steps = std::max (1, (int) std::lround (sampleRate * rampSeconds)); }
    void snap() noexcept { cur = target; countdown = 0; }
    void setTarget (float t) noexcept
    {
        if (t == target) return;
        target = t;
        countdown = steps;
        inc = (target - cur) / (float) steps;
    }
    float next() noexcept
    {
        if (countdown > 0) { cur += inc; if (--countdown == 0) cur = target; }
        return cur;
    }
private:
    float cur = 0.f, target = 0.f, inc = 0.f;
    int steps = 1, countdown = 0;
};

/** Peak envelope follower fed by the mono sum (2 ms attack, 100 ms release). */
class EnvelopeDetector
{
public:
    void prepare (double sampleRate)
    {
        att = (float) std::exp (-1.0 / (sampleRate * 0.002));
        rel = (float) std::exp (-1.0 / (sampleRate * 0.100));
        env = 0.f;
    }
    void reset() noexcept { env = 0.f; }
    float process (float x) noexcept
    {
        const float a = std::fabs (x);
        const float c = a > env ? att : rel;
        env = c * env + (1.f - c) * a;
        return env;
    }
private:
    float att = 0.f, rel = 0.f, env = 0.f;
};

/** One modulation generator, unipolar 0..1 output.
    SINE: LFO.  RAND: smoothed sample & hold.  ENV: input level above the threshold (speed = response).
    TRIG: crossing the threshold fires a 1 -> 0 ramp lasting 1/speed seconds. */
class ModGenerator
{
public:
    enum Wave { Sine = 0, Rand = 1, Env = 2, Trig = 3 };

    void prepare (double sr, uint32_t seed) { sampleRate = sr; seed0 = seed ? seed : 1u; reset(); }
    void reset() noexcept
    {
        rng = seed0;
        phase = 0.f; target = value = nextRand();
        envSmoothed = 0.f; trigPos = 1.f; trigActive = false; holdoff = 0; prevAbove = false;
    }
    void setParams (float speedHz, int w, float thresholdDb) noexcept
    {
        speed = std::clamp (speedHz, 0.01f, 20.f);
        wave  = (Wave) std::clamp (w, 0, 3);
        thr   = std::clamp (thresholdDb, -60.f, -3.f);
        phaseInc = (float) (speed / sampleRate);
        randCoef = (float) (1.0 - std::exp (-1.0 / (sampleRate * std::max (0.002, 0.2 / speed))));
        const double tau = std::clamp (0.5 / (double) speed, 0.005, 3.0);
        envCoef = (float) (1.0 - std::exp (-1.0 / (sampleRate * tau)));
    }
    float process (float envDb) noexcept
    {
        switch (wave)
        {
            case Sine:
                phase += phaseInc; if (phase >= 1.f) phase -= 1.f;
                return 0.5f + 0.5f * std::sin (6.2831853f * phase);
            case Rand:
                phase += phaseInc; if (phase >= 1.f) { phase -= 1.f; target = nextRand(); }
                value += randCoef * (target - value);
                return value;
            case Env:
            {
                const float raw = std::clamp ((envDb - thr) / (-thr), 0.f, 1.f);
                envSmoothed += envCoef * (raw - envSmoothed);
                return envSmoothed;
            }
            case Trig:
            {
                const bool above = envDb > thr;
                if (holdoff > 0) --holdoff;
                if (above && ! prevAbove && holdoff == 0) { trigPos = 0.f; trigActive = true; holdoff = (int) (0.05 * sampleRate); }
                prevAbove = above;
                if (trigActive) { trigPos += phaseInc; if (trigPos >= 1.f) { trigPos = 1.f; trigActive = false; } }
                return 1.f - trigPos;
            }
        }
        return 0.f;
    }
private:
    float nextRand() noexcept { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (float) (rng & 0xFFFFFF) / 16777215.f; }
    double sampleRate = 44100.0;
    Wave wave = Sine;
    float speed = 1.f, thr = -30.f, phaseInc = 0.f, randCoef = 0.f, envCoef = 0.f;
    float phase = 0.f, value = 0.5f, target = 0.5f, envSmoothed = 0.f, trigPos = 1.f;
    bool trigActive = false, prevAbove = false;
    int holdoff = 0;
    uint32_t rng = 1u, seed0 = 1u;
};

struct GenSettings
{
    bool  on = false;
    float speedHz = 1.f;        // 0.05 .. 9.9 Hz
    float depth = 0.5f;         // 0..1
    int   wave = ModGenerator::Sine;
    float thresholdDb = -30.f;  // ENV / TRIG only
};

struct Settings
{
    float delayTimeMs = 500.f;
    float fbLevel = 0.25f;          // 0..0.99
    float fbLowCutHz = 20.f;        // <= 20 Hz = off
    float fbHighCutHz = 20000.f;    // >= 20 kHz = off
    bool  fbInvert = false;
    float wetLevel = 1.f, directLevel = 0.f;
    bool  directStraight = true;    // false: the dry signal pans opposite to the delay (DIRECT switch off)
    float delayModRange = 0.8f;     // +- fraction of the time at depth 1 (0.2 normal, 0.8 DEEP MOD)
    bool  dynReverse = false;       // false = ducking, true = swell
    bool  dynDelayVol = true, dynFeedback = false, dynDirect = false;
    GenSettings gen[3];             // 0 DELAY, 1 PAN, 2 DYN
};

/** Signal flow (from the delay plugin's diagram):
    in -> mono 0.5(L+R) -> envelope detector -> 3 mod generators (DELAY / PAN / DYN)
    mono -> (+ feedback) -> DELAY (Hermite) -> feedback x DYN -> low cut -> high cut -> invert -> back into the line
    delay out x DYN gain -> pan matrix (delay and direct-mono pan opposite ways) -> out. */
class DelayEngine
{
public:
    static constexpr float kMaxDelayMs = 5000.f;

    void prepare (double sampleRate);
    void reset();
    void process (float* left, float* right, int numSamples, const Settings& s) noexcept;

private:
    float readHermite (float delaySamples) const noexcept;
    void updateFilters (float highCutHz, float lowCutHz) noexcept;

    double sr = 44100.0;
    std::vector<float> buffer;
    int mask = 0, writePos = 0;
    bool needsSnap = true;

    LinearSmoother timeMs, wetGain, dirGain;
    EnvelopeDetector envDet;
    ModGenerator gens[3];

    float lpState = 0.f, hpState = 0.f, lpA = 1.f, hpA = 1.f;
    bool lpBypass = true, hpBypass = true;
    float lastHigh = -1.f, lastLow = -1.f;
};

} // namespace linus::fx::groove
