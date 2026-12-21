#include "fx/MasterEq.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <cmath>
#include <cstring>

namespace linus
{
using namespace fx::geq;

namespace
{
bool changesSound (const BandParams& p) noexcept
{
    return p.enabled && (! shapeUsesGain (p.shape) || std::abs (p.gainDb) > 1.0e-6);
}

bool dynamicOn (const BandParams& p, const DynParams& d) noexcept
{
    return p.enabled && d.on && shapeSupportsDynamics (p.shape) && std::abs (d.rangeDb) >= 0.05;
}
} // namespace

MasterEq::MasterEq()
{
    resetToDefaults();
    prepare (44100.0);
}

BandParams MasterEq::defaultBand (int band)
{
    BandParams p;
    switch (band)
    {
        case 0:  p.shape = Shape::LowCut;    p.freqHz = 30.0;    p.q = range::kButterworthQ; p.slopeDbOct = 12.0; p.enabled = false; break;
        case 1:  p.shape = Shape::LowShelf;  p.freqHz = 100.0;   p.q = range::kButterworthQ; p.slopeDbOct = 6.0;  p.enabled = true;  break;
        case 2:  p.shape = Shape::Bell;      p.freqHz = 400.0;   p.q = 1.0;                  p.slopeDbOct = 12.0; p.enabled = true;  break;
        case 3:  p.shape = Shape::Bell;      p.freqHz = 2500.0;  p.q = 1.0;                  p.slopeDbOct = 12.0; p.enabled = true;  break;
        case 4:  p.shape = Shape::HighShelf; p.freqHz = 8000.0;  p.q = range::kButterworthQ; p.slopeDbOct = 6.0;  p.enabled = true;  break;
        default: p.shape = Shape::HighCut;   p.freqHz = 18000.0; p.q = range::kButterworthQ; p.slopeDbOct = 12.0; p.enabled = false; break;
    }
    p.gainDb = 0.0;
    return p;
}

const char* MasterEq::defaultBandName (int band)
{
    static const char* names[kNumBands] = { "Low cut", "Low shelf", "Low mid", "High mid", "High shelf", "High cut" };
    return names[juce::jlimit (0, kNumBands - 1, band)];
}

BandParams MasterEq::getBand (int band) const noexcept
{
    const auto& b = bands[(size_t) juce::jlimit (0, kNumBands - 1, band)];
    BandParams p;
    p.enabled = b.enabled.load();
    p.shape = (Shape) juce::jlimit (0, (int) Shape::Count - 1, b.shape.load());
    p.freqHz = b.freqHz.load();
    p.gainDb = b.gainDb.load();
    p.q = b.q.load();
    p.slopeDbOct = b.slopeDbOct.load();
    return sanitised (p);
}

void MasterEq::setBand (int band, const BandParams& in) noexcept
{
    if (! juce::isPositiveAndBelow (band, kNumBands)) return;
    const auto p = sanitised (in);
    auto& b = bands[(size_t) band];
    b.shape.store ((int) p.shape);
    b.freqHz.store ((float) p.freqHz);
    b.gainDb.store ((float) p.gainDb);
    b.q.store ((float) p.q);
    b.slopeDbOct.store ((float) p.slopeDbOct);
    b.enabled.store (p.enabled);
}

void MasterEq::resetToDefaults() noexcept
{
    for (int i = 0; i < kNumBands; ++i)
    {
        setBand (i, defaultBand (i));
        setDynamics (i, DynParams {});
    }
    outputGainDb.store (0.0f);
    on.store (true);
}

bool MasterEq::isActive() const noexcept
{
    if (! on.load()) return false;
    if (std::abs (outputGainDb.load()) > 1.0e-4f) return true;
    for (int i = 0; i < kNumBands; ++i) if (changesSound (getBand (i)) || isDynamic (i)) return true;
    return false;
}

DynParams MasterEq::getDynamics (int band) const noexcept
{
    const auto& b = bands[(size_t) juce::jlimit (0, kNumBands - 1, band)];
    DynParams d;
    d.on = b.dynOn.load();
    d.thresholdDb = b.dynThresholdDb.load();
    d.rangeDb = b.dynRangeDb.load();
    d.ratio = b.dynRatio.load();
    d.attackMs = b.dynAttackMs.load();
    d.releaseMs = b.dynReleaseMs.load();
    return sanitised (d);
}

void MasterEq::setDynamics (int band, const DynParams& in) noexcept
{
    if (! juce::isPositiveAndBelow (band, kNumBands)) return;
    const auto d = sanitised (in);
    auto& b = bands[(size_t) band];
    b.dynThresholdDb.store ((float) d.thresholdDb);
    b.dynRangeDb.store ((float) d.rangeDb);
    b.dynRatio.store ((float) d.ratio);
    b.dynAttackMs.store ((float) d.attackMs);
    b.dynReleaseMs.store ((float) d.releaseMs);
    b.dynOn.store (d.on);
}

bool MasterEq::isDynamic (int band) const noexcept { return dynamicOn (getBand (band), getDynamics (band)); }

float MasterEq::gainReductionDb (int band) const noexcept
{
    return bands[(size_t) juce::jlimit (0, kNumBands - 1, band)].gainReductionDb.load (std::memory_order_relaxed);
}

float MasterEq::detectorLevelDb (int band) const noexcept
{
    return bands[(size_t) juce::jlimit (0, kNumBands - 1, band)].detectorLevelDb.load (std::memory_order_relaxed);
}

MasterEq::Curve MasterEq::curve (double sampleRate) const
{
    Curve c;
    c.sampleRate = sampleRate > 0 ? sampleRate : 44100.0;
    c.on = on.load();
    c.trimDb = outputGainDb.load();
    for (int i = 0; i < kNumBands; ++i)
    {
        const auto p = getBand (i);
        const auto idx = (size_t) i;
        c.used[idx] = changesSound (p);
        if (c.used[idx]) c.chains[idx] = designBand (p, c.sampleRate);

        // live: the static gain plus what the dynamics take off right now
        const double gr = gainReductionDb (i);
        c.anyDynamic = c.anyDynamic || dynamicOn (p, getDynamics (i));
        if (p.enabled && shapeUsesGain (p.shape) && gr < -0.01)
        {
            auto live = p;
            live.gainDb = juce::jlimit (range::kGainMin, range::kGainMax, p.gainDb + gr);
            c.liveUsed[idx] = true;
            c.liveChains[idx] = designBand (live, c.sampleRate);
        }
        else
        {
            c.liveUsed[idx] = c.used[idx];
            c.liveChains[idx] = c.chains[idx];
        }
    }
    return c;
}

double MasterEq::Curve::bandDb (int band, double hz, bool live) const
{
    if (! juce::isPositiveAndBelow (band, kNumBands)) return 0.0;
    const auto idx = (size_t) band;
    if (! (live ? liveUsed[idx] : used[idx])) return 0.0;
    return toDb (digitalResponse (live ? liveChains[idx] : chains[idx], juce::jmin (hz, sampleRate * 0.4999), sampleRate));
}

double MasterEq::Curve::totalDb (double hz, bool live) const
{
    if (! on) return 0.0;
    double db = trimDb;
    for (int i = 0; i < kNumBands; ++i) db += bandDb (i, hz, live);
    return db;
}

// ------------------------------------------------------------------------------------------------
// Audio thread
// ------------------------------------------------------------------------------------------------

void MasterEq::Runtime::clearStates() noexcept { std::memset (z, 0, sizeof (z)); }

void MasterEq::prepare (double sampleRate) noexcept
{
    fs = sampleRate > 0 ? sampleRate : 44100.0;
    // one-pole smoothing per 32-sample control block with a 10 ms time constant
    smoothAlpha = 1.0 - std::exp (-(double) kControlBlock / (0.010 * fs));
    for (auto& r : rt) r.dyn.prepare (fs);
    reset();
}

void MasterEq::reset() noexcept
{
    for (int i = 0; i < kNumBands; ++i)
    {
        auto& r = rt[(size_t) i];
        const auto t = targetOf (i);
        r.shape = t.shape;
        r.logF = std::log2 (t.freqHz); r.g = t.gainDb; r.logQ = std::log2 (t.q); r.slope = t.slopeDbOct;
        r.designedOnce = false;
        r.chain = {};
        r.clearStates();
        r.dyn.reset();
        r.dynOff = 0.0;
        r.mix = r.mixFrom = r.mixTo = (on.load() && (changesSound (t) || isDynamic (i))) ? 1.0 : 0.0;
        bands[(size_t) i].gainReductionDb.store (0.0f);
        bands[(size_t) i].detectorLevelDb.store (-120.0f);
    }
    outGain = on.load() ? juce::Decibels::decibelsToGain (outputGainDb.load()) : 1.0f;
}

BandParams MasterEq::targetOf (int band) const noexcept { return getBand (band); }

void MasterEq::controlTick (int band, int len, const BandParams& t, bool dynamic) noexcept
{
    auto& r = rt[(size_t) band];
    // a dynamic band stays in while it is dynamic and until its gain reduction has been released
    bool want = on.load (std::memory_order_relaxed) && (changesSound (t) || dynamic || r.dynOff != 0.0);

    if (t.shape != r.shape)
    {
        want = false;   // fade the old shape out first, then switch
        if (r.mix <= 0.0) { r.shape = t.shape; r.clearStates(); r.designedOnce = false; }
    }

    const double tf = std::log2 (t.freqHz), tq = std::log2 (t.q);
    if (r.mix <= 0.0)
    {
        // silent band: jump straight to the target, so a band that fades in doesn't sweep
        r.logF = tf; r.g = t.gainDb; r.logQ = tq;
    }
    else
    {
        auto approach = [this] (double& v, double target, double eps)
        {
            v += smoothAlpha * (target - v);
            if (std::abs (target - v) < eps) v = target;
        };
        approach (r.logF, tf, 1.0e-5);
        approach (r.g, t.gainDb, 1.0e-4);
        approach (r.logQ, tq, 1.0e-5);
    }
    r.slope = t.slopeDbOct;

    r.mixFrom = r.mix;
    const double step = (double) len / (double) kRampSamples;
    r.mix = want ? juce::jmin (1.0, r.mix + step) : juce::jmax (0.0, r.mix - step);
    r.mixTo = r.mix;

    if (r.mixFrom <= 0.0 && r.mixTo <= 0.0)
    {
        if (r.designedOnce) { r.clearStates(); r.designedOnce = false; }
        return;
    }

    // effective gain = smoothed static gain + dynamic offset (MinPhaseEngine: g_eff = g + dynDb)
    const double gEff = juce::jlimit (range::kGainMin, range::kGainMax, r.g + r.dynOff);
    if (! r.designedOnce || r.logF != r.dLogF || gEff != r.dG || r.logQ != r.dLogQ || r.slope != r.dSlope)
    {
        BandParams p;
        p.enabled = true;
        p.shape = r.shape;
        p.freqHz = std::exp2 (r.logF);
        p.gainDb = gEff;
        p.q = std::exp2 (r.logQ);
        p.slopeDbOct = r.slope;
        const auto next = designBand (p, fs);
        // Section slots keep their meaning while parameters move (see the pole ordering in the design), so states carry
        // over; sections that appear start from silence.
        for (int s = r.chain.n; s < next.n; ++s)
            for (auto& ch : r.z) ch[s][0] = ch[s][1] = 0.0;
        r.chain = next;
        r.dLogF = r.logF; r.dG = gEff; r.dLogQ = r.logQ; r.dSlope = r.slope;
        r.designedOnce = true;
    }
}

void MasterEq::process (float* left, float* right, int numSamples) noexcept
{
    float* io[2] = { left, right };
    const float gainTarget = on.load (std::memory_order_relaxed) ? juce::Decibels::decibelsToGain (outputGainDb.load (std::memory_order_relaxed)) : 1.0f;

    const bool eqOn = on.load (std::memory_order_relaxed);
    std::array<BandParams, kNumBands> targets;
    std::array<DynParams, kNumBands> dyns;
    std::array<bool, kNumBands> dynamic {};
    for (int b = 0; b < kNumBands; ++b)
    {
        targets[(size_t) b] = targetOf (b);
        dyns[(size_t) b] = getDynamics (b);
        dynamic[(size_t) b] = eqOn && dynamicOn (targets[(size_t) b], dyns[(size_t) b]);
    }

    for (int start = 0; start < numSamples; start += kControlBlock)
    {
        const int len = juce::jmin (kControlBlock, numSamples - start);

        // 1. Dynamics: every detector reads this block of the EQ input before any band has filtered it (the trigger is
        //    the pre-EQ signal, as in GeneralEQ-24B), then the offsets go into this block's filter designs.
        for (int b = 0; b < kNumBands; ++b)
        {
            auto& r = rt[(size_t) b];
            const auto idx = (size_t) b;
            if (! dynamic[idx] && r.dynOff == 0.0 && bands[idx].gainReductionDb.load (std::memory_order_relaxed) == 0.0f)
            {
                r.dyn.process (left + start, right + start, len, dyns[idx], false);   // lets a running detector rest
                continue;
            }
            r.dyn.setTrigger (targets[idx].shape, targets[idx].freqHz, targets[idx].q);
            r.dynOff = r.dyn.process (left + start, right + start, len, dyns[idx], dynamic[idx]);
            bands[idx].gainReductionDb.store ((float) r.dynOff, std::memory_order_relaxed);
            bands[idx].detectorLevelDb.store (dynamic[idx] ? (float) r.dyn.levelDb() : -120.0f, std::memory_order_relaxed);
        }

        // 2. Bands in series
        for (int b = 0; b < kNumBands; ++b)
        {
            controlTick (b, len, targets[(size_t) b], dynamic[(size_t) b]);
            auto& r = rt[(size_t) b];
            if ((r.mixFrom <= 0.0 && r.mixTo <= 0.0) || r.chain.n == 0) continue;

            const bool fullyOn = r.mixFrom >= 1.0 && r.mixTo >= 1.0;
            for (int c = 0; c < 2; ++c)
            {
                float* x = io[c] + start;
                auto& z = r.z[c];
                for (int i = 0; i < len; ++i)
                {
                    const double in = x[i];
                    double y = in;
                    for (int s = 0; s < r.chain.n; ++s)
                    {
                        const auto& q = r.chain.s[(size_t) s];
                        const double out = q.b0 * y + z[s][0];
                        z[s][0] = q.b1 * y - q.a1 * out + z[s][1];
                        z[s][1] = q.b2 * y - q.a2 * out;
                        y = out;
                    }
                    if (fullyOn) x[i] = (float) y;
                    else
                    {
                        const double m = r.mixFrom + (r.mixTo - r.mixFrom) * (double) (i + 1) / (double) len;
                        x[i] = (float) (in + m * (y - in));
                    }
                }
            }
        }

        // Output trim, ramped (about 5 ms per 32-sample block at 48 kHz)
        if (outGain != gainTarget || outGain != 1.0f)
        {
            const float from = outGain;
            float to = from + (gainTarget - from) * 0.15f;
            if (std::abs (gainTarget - to) < 1.0e-5f) to = gainTarget;
            for (int c = 0; c < 2; ++c)
            {
                float* x = io[c] + start;
                if (from == to) juce::FloatVectorOperations::multiply (x, to, len);
                else for (int i = 0; i < len; ++i) x[i] *= from + (to - from) * (float) (i + 1) / (float) len;
            }
            outGain = to;
        }
    }
}

} // namespace linus
