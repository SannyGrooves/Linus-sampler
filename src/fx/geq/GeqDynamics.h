#pragma once
// Dynamic EQ control core, ported from GeneralEQ-24B (DSP/Dynamics.*, spec DY-01 ... DY-04), JUCE-free.
//
// Per dynamic band:   EQ input -> band-limited trigger filter -> power detector -> level L [dB]
//                     a = gain computer(L, T, ratio, |r|) in [0,1]   (6 dB soft knee)
//                     offset = r * a  (dB), smoothed with attack (more reduction) / release (less reduction)
//                     the EQ designs the band with  g_eff = g_static + offset  (same filter, time-varying gain).
//
// Level convention: L = 10*log10(2 * mean-square) of the filtered trigger, so a sine at the band centre reads its peak
// level in dBFS (full-scale sine = 0 dB).
// Gain computer: overshoot o = softknee(L - T);  a = clamp(o * (1 - 1/ratio) / |r|, 0, 1): the band gain moves by
// (1 - 1/ratio) dB per dB of overshoot, up to the range r. Ratio 20:1 with a short attack makes the band a limiter.
//
// Changes for the sampler's master output (used for limiting):
//  - downward only: range is 0 ... -30 dB (the original also allows upward ranges);
//  - stereo-linked on the louder channel (the original averages the channels), so a peak on one side is caught;
//  - Band trigger only (no Free trigger, Auto threshold or external sidechain).

#include "fx/geq/GeqFilterDesign.h"

namespace linus::fx::geq
{
namespace dynrange
{
constexpr double kThresholdMin = -60.0, kThresholdMax = 0.0, kThresholdDefault = -18.0;
constexpr double kRangeMin = -30.0, kRangeMax = 0.0, kRangeDefault = -9.0;
constexpr double kRatioMin = 1.0, kRatioMax = 20.0, kRatioDefault = 20.0;
constexpr double kAttackMinMs = 0.1, kAttackMaxMs = 500.0, kAttackDefaultMs = 1.0;
constexpr double kReleaseMinMs = 5.0, kReleaseMaxMs = 5000.0, kReleaseDefaultMs = 100.0;
} // namespace dynrange

constexpr double kDynKneeDb = 6.0;

/** Overshoot in dB above the threshold with a 6 dB soft knee centred on it. */
double dynSoftKnee (double overshootDb) noexcept;
/** a in [0,1] (see above). rangeDb == 0 -> 0. */
double dynGainFactor (double levelDb, double thresholdDb, double ratio, double rangeDb) noexcept;
/** Bell, Low/High Shelf and Flat Tilt can be dynamic (cuts, notch, band pass and all pass cannot). */
bool shapeSupportsDynamics (Shape s) noexcept;

struct DynParams
{
    bool on = false;
    double thresholdDb = dynrange::kThresholdDefault;
    double rangeDb = dynrange::kRangeDefault;
    double ratio = dynrange::kRatioDefault;
    double attackMs = dynrange::kAttackDefaultMs;
    double releaseMs = dynrange::kReleaseDefaultMs;

    bool operator== (const DynParams& o) const noexcept
    {
        return on == o.on && thresholdDb == o.thresholdDb && rangeDb == o.rangeDb && ratio == o.ratio
               && attackMs == o.attackMs && releaseMs == o.releaseMs;
    }
};

/** Clamps every field into its range (non-finite values fall back to the defaults). */
DynParams sanitised (DynParams p) noexcept;

/** One dynamic band: trigger filter + level detector on both channels + gain computer + attack/release.
    Real-time safe: no allocation, the trigger filter is redesigned only when the band's shape, frequency or Q changes. */
class DynBand
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept;

    /** Trigger follows the band: band-pass at f0 (Bell, Flat Tilt; 0 dB peak), low-pass (Low Shelf) or high-pass (High Shelf). */
    void setTrigger (Shape shape, double freqHz, double q) noexcept;

    /** Reads one block of the EQ input and moves the gain offset. With `active` false the offset returns to 0 within
        about 30 ms and the detector rests. Returns the offset in dB (<= 0). */
    double process (const float* left, const float* right, int numSamples, const DynParams& p, bool active) noexcept;

    double offsetDb() const noexcept { return off; }
    double levelDb() const noexcept { return level; }

private:
    struct Sec { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
    void design() noexcept;

    Sec sec;
    double z[2][2] {};
    double pw[2] {};
    double off = 0.0, level = -120.0, fs = 48000.0;
    Shape shape = Shape::Bell;
    double freq = 1000.0, q = 1.0;
    bool designed = false, running = false;
};

} // namespace linus::fx::geq
