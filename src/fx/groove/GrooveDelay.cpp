#include "fx/groove/GrooveDelay.h"

namespace linus::fx::groove
{

void DelayEngine::prepare (double sampleRate)
{
    sr = sampleRate > 0 ? sampleRate : 44100.0;
    int need = (int) (kMaxDelayMs * 0.001 * sr) + 16, size = 1;
    while (size < need) size <<= 1;
    buffer.assign ((size_t) size, 0.f);
    mask = size - 1;

    timeMs.reset (sr, 0.08);
    wetGain.reset (sr, 0.03);
    dirGain.reset (sr, 0.03);
    envDet.prepare (sr);
    for (int i = 0; i < 3; ++i) gens[i].prepare (sr, 1234u + 7919u * (uint32_t) i);
    lastHigh = lastLow = -1.f;
    reset();
}

void DelayEngine::reset()
{
    std::fill (buffer.begin(), buffer.end(), 0.f);
    writePos = 0; lpState = hpState = 0.f;
    envDet.reset();
    for (auto& g : gens) g.reset();
    needsSnap = true;
}

void DelayEngine::updateFilters (float highCutHz, float lowCutHz) noexcept
{
    if (highCutHz == lastHigh && lowCutHz == lastLow) return;
    lastHigh = highCutHz; lastLow = lowCutHz;
    const double twoPi = 6.283185307179586;
    lpBypass = highCutHz >= 20000.f;
    if (! lpBypass) lpA = (float) (1.0 - std::exp (-twoPi * std::clamp ((double) highCutHz, 100.0, 0.45 * sr) / sr));
    hpBypass = lowCutHz <= 20.f;
    if (! hpBypass) hpA = (float) (1.0 - std::exp (-twoPi * std::clamp ((double) lowCutHz, 20.0, 0.45 * sr) / sr));
}

// 4-point Hermite. Needs delay >= 3 samples so all four taps are already written.
float DelayEngine::readHermite (float d) const noexcept
{
    const double rp = (double) writePos - (double) d;
    const int i = (int) std::floor (rp);
    const float f = (float) (rp - (double) i);
    const float y0 = buffer[(size_t) ((i - 1) & mask)];
    const float y1 = buffer[(size_t) (i & mask)];
    const float y2 = buffer[(size_t) ((i + 1) & mask)];
    const float y3 = buffer[(size_t) ((i + 2) & mask)];
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * f + c2) * f + c1) * f + y1;
}

void DelayEngine::process (float* L, float* R, int n, const Settings& s) noexcept
{
    if (buffer.empty()) return;
    timeMs.setTarget (std::clamp (s.delayTimeMs, 1.f, kMaxDelayMs));
    wetGain.setTarget (s.wetLevel);
    dirGain.setTarget (s.directLevel);
    if (needsSnap)
    {
        for (auto* sm : { &timeMs, &wetGain, &dirGain }) sm->snap();
        needsSnap = false;
    }

    for (int g = 0; g < 3; ++g)
        gens[g].setParams (s.gen[g].speedHz, s.gen[g].wave, s.gen[g].thresholdDb);
    updateFilters (s.fbHighCutHz, s.fbLowCutHz);

    const float fbSign = s.fbInvert ? -1.f : 1.f;
    const float fbLevel = std::clamp (s.fbLevel, 0.f, 0.99f);
    const float maxD = (float) (buffer.size() - 8);
    const bool delayMod = s.gen[0].on, panMod = s.gen[1].on, dynMod = s.gen[2].on;
    const float dDly = s.gen[0].depth, dPan = s.gen[1].depth, dDyn = s.gen[2].depth;
    const bool needEnv = (delayMod && s.gen[0].wave >= ModGenerator::Env) || (panMod && s.gen[1].wave >= ModGenerator::Env)
                      || (dynMod && s.gen[2].wave >= ModGenerator::Env);

    for (int i = 0; i < n; ++i)
    {
        const float l = L[i], r = R[i];
        const float mono = 0.5f * (l + r);
        const float env = envDet.process (mono);
        const float envDb = needEnv ? 20.f * std::log10 (std::max (env, 1.0e-6f)) : -120.f;

        // DYN: normal = ducking, REVERSE = swell with level
        float dynGain = 1.f;
        if (dynMod)
        {
            const float u = gens[2].process (envDb);
            dynGain = s.dynReverse ? (1.f - dDyn + dDyn * u) : (1.f - dDyn * u);
        }

        // DELAY modulation
        float d = timeMs.next() * 0.001f * (float) sr;
        if (delayMod) d += d * (2.f * gens[0].process (envDb) - 1.f) * dDly * s.delayModRange;
        d = std::clamp (d, 3.f, maxD);

        const float delayed = readHermite (d);

        // Feedback path: x DYN -> low cut -> high cut -> invert, clamped for safety
        float fb = delayed * fbLevel * (s.dynFeedback ? dynGain : 1.f);
        if (! hpBypass) { hpState += hpA * (fb - hpState); fb -= hpState; }
        if (! lpBypass) { lpState += lpA * (fb - lpState); fb = lpState; }
        fb = std::clamp (fb * fbSign, -4.f, 4.f);
        if (std::abs (fb) < 1.0e-20f) fb = 0.f;

        buffer[(size_t) writePos] = mono + fb;
        writePos = (writePos + 1) & mask;

        const float wet = delayed * wetGain.next() * (s.dynDelayVol ? dynGain : 1.f);
        const float dg  = dirGain.next() * (s.dynDirect ? dynGain : 1.f);
        const float dl = l * dg, dr = r * dg;

        // PAN modulation: delay and direct-mono pan in opposite directions
        float g = 0.5f;
        if (panMod) g = 0.5f + (gens[1].process (envDb) - 0.5f) * dPan;
        const float toR = std::min (1.f, 2.f * g);
        const float toL = std::min (1.f, 2.f * (1.f - g));

        if (s.directStraight) { L[i] = dl + wet * toL; R[i] = dr + wet * toR; }
        else
        {
            const float dm = 0.5f * (dl + dr);
            L[i] = dm * toR + wet * toL;
            R[i] = dm * toL + wet * toR;
        }
    }
}

} // namespace linus::fx::groove
