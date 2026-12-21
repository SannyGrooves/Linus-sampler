#pragma once

#include "fx/geq/GeqDynamics.h"
#include "fx/geq/GeqFilterDesign.h"

#include <array>
#include <atomic>

namespace linus
{

/** Master EQ on the main output (GeneralEQ-24B filter design and dynamic EQ, see fx/geq).
    Six bands, each with a selectable shape, plus an output trim. Settings are atomics written by the message
    thread; `process` runs on the audio thread, smooths the settings at a 32-sample control rate, redesigns the
    analog-matched biquads only while something moves, and ramps bands in and out so nothing clicks.
    A Bell, shelf or Flat Tilt band can be made dynamic: it then pulls its frequency range down when that range
    of the input goes over the band's threshold (a frequency-selective limiter at 20:1).
    With every band flat and static (the default) it does no work at all and leaves the signal bit-exact. */
class MasterEq
{
public:
    static constexpr int kNumBands = 6;
    static constexpr int kControlBlock = 32;
    static constexpr int kRampSamples = 256;

    struct BandState
    {
        std::atomic<bool> enabled { false };
        std::atomic<int> shape { 0 };
        std::atomic<float> freqHz { 1000.0f }, gainDb { 0.0f }, q { 1.0f }, slopeDbOct { 12.0f };
        // dynamics
        std::atomic<bool> dynOn { false };
        std::atomic<float> dynThresholdDb { -18.0f }, dynRangeDb { -9.0f }, dynRatio { 20.0f }, dynAttackMs { 1.0f }, dynReleaseMs { 100.0f };
        // meters, written by the audio thread
        std::atomic<float> gainReductionDb { 0.0f }, detectorLevelDb { -120.0f };
    };

    MasterEq();

    // ---- message thread
    static fx::geq::BandParams defaultBand (int band);
    static const char* defaultBandName (int band);
    fx::geq::BandParams getBand (int band) const noexcept;
    void setBand (int band, const fx::geq::BandParams& p) noexcept;
    void resetToDefaults() noexcept;
    /** True when the EQ is switched on and at least one band changes the sound (or is dynamic), or the output trim is not 0 dB. */
    bool isActive() const noexcept;

    fx::geq::DynParams getDynamics (int band) const noexcept;
    void setDynamics (int band, const fx::geq::DynParams& d) noexcept;
    /** The band's settings make it dynamic: switched on, a shape that supports dynamics, a range of at least 0.05 dB. */
    bool isDynamic (int band) const noexcept;
    /** Current dynamic gain change of the band in dB (0 or below), and the level its detector reads (dBFS, sine peak). */
    float gainReductionDb (int band) const noexcept;
    float detectorLevelDb (int band) const noexcept;

    /** Snapshot of the current settings as digital filters (message thread), for drawing the response curve.
        The "live" curve includes the gain reduction the dynamic bands apply right now. */
    struct Curve
    {
        std::array<fx::geq::SectionChain, kNumBands> chains {}, liveChains {};
        std::array<bool, kNumBands> used {}, liveUsed {};
        double trimDb = 0.0, sampleRate = 44100.0;
        bool on = true, anyDynamic = false;
        double bandDb (int band, double hz, bool live = false) const;
        double totalDb (double hz, bool live = false) const;
    };
    Curve curve (double sampleRate) const;

    std::atomic<bool> on { true };              // EQ in / out
    std::atomic<float> outputGainDb { 0.0f };   // -24..+24 dB

    // ---- audio thread
    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    void process (float* left, float* right, int numSamples) noexcept;

private:
    struct Runtime
    {
        fx::geq::Shape shape = fx::geq::Shape::Bell;
        double logF = 10.0, g = 0.0, logQ = 0.0, slope = 12.0;   // smoothed: log2(Hz), dB, log2(Q), dB/oct
        bool designedOnce = false;
        double dLogF = -1, dG = -1, dLogQ = -1, dSlope = -1;    // values the current design was made for
        fx::geq::SectionChain chain;
        double z[2][fx::geq::kMaxSections][2] {};
        double mix = 0.0;                                         // 0..1 ramp of the band
        double mixFrom = 0.0, mixTo = 0.0;                        // ramp over the current control block
        fx::geq::DynBand dyn;                                     // detector + gain computer
        double dynOff = 0.0;                                      // current dynamic offset (dB), added to g
        void clearStates() noexcept;
    };

    void controlTick (int band, int len, const fx::geq::BandParams& t, bool dynamic) noexcept;
    fx::geq::BandParams targetOf (int band) const noexcept;

    std::array<BandState, kNumBands> bands;
    std::array<Runtime, kNumBands> rt;
    double fs = 44100.0;
    double smoothAlpha = 0.0;    // per control block
    float outGain = 1.0f;        // current output trim (linear)
};

} // namespace linus
