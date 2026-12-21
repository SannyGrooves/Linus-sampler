#pragma once

#include "fx/geq/GeqFilterDesign.h"

#include <array>
#include <atomic>

namespace linus
{

/** Master EQ on the main output (GeneralEQ-24B filter design, see fx/geq).
    Six bands, each with a selectable shape, plus an output trim. Settings are atomics written by the message
    thread; `process` runs on the audio thread, smooths the settings at a 32-sample control rate, redesigns the
    analog-matched biquads only while something moves, and ramps bands in and out so nothing clicks.
    With every band flat (the default) it does no work at all and leaves the signal bit-exact. */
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
    };

    MasterEq();

    // ---- message thread
    static fx::geq::BandParams defaultBand (int band);
    static const char* defaultBandName (int band);
    fx::geq::BandParams getBand (int band) const noexcept;
    void setBand (int band, const fx::geq::BandParams& p) noexcept;
    void resetToDefaults() noexcept;
    /** True when the EQ is switched on and at least one band changes the sound, or the output trim is not 0 dB. */
    bool isActive() const noexcept;

    /** Snapshot of the current settings as digital filters (message thread), for drawing the response curve. */
    struct Curve
    {
        std::array<fx::geq::SectionChain, kNumBands> chains {};
        std::array<bool, kNumBands> used {};
        double trimDb = 0.0, sampleRate = 44100.0;
        bool on = true;
        double bandDb (int band, double hz) const;
        double totalDb (double hz) const;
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
        void clearStates() noexcept;
    };

    void controlTick (int band, int len) noexcept;
    fx::geq::BandParams targetOf (int band) const noexcept;

    std::array<BandState, kNumBands> bands;
    std::array<Runtime, kNumBands> rt;
    double fs = 44100.0;
    double smoothAlpha = 0.0;    // per control block
    float outGain = 1.0f;        // current output trim (linear)
};

} // namespace linus
