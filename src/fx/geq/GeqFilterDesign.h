#pragma once

// Filter design ported from GeneralEQ-24B-Pro (VSTProject/GeneralEQ24B/GeneralEQ-24B-Pro/Source/DSP):
// BandParams.h (shape model, ranges) and FilterDesign.* (analog prototypes -> analog-matched minimum-phase biquads).
// Pipeline:  BandParams --designAnalog()--> AnalogChain --digitise()--> SectionChain (biquads).
// The same functions drive the audio path and the curve in the master EQ panel, so what you see is what you hear.
// JUCE-free and allocation-free.

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>

namespace linus::fx::geq
{
enum class Shape : int
{
    Bell = 0,
    LowShelf,
    LowCut,
    HighShelf,
    HighCut,
    Notch,
    BandPass,
    TiltShelf,
    FlatTilt,
    AllPass,
    Count
};

const char* shapeName (Shape s) noexcept;

/** Shapes with a gain control (cut / notch / pass shapes have none). */
inline bool shapeUsesGain (Shape s) noexcept
{
    return s == Shape::Bell || s == Shape::LowShelf || s == Shape::HighShelf || s == Shape::TiltShelf || s == Shape::FlatTilt;
}
/** Shapes whose Slope control does something. */
inline bool shapeUsesSlope (Shape s) noexcept
{
    return s == Shape::LowCut || s == Shape::HighCut || s == Shape::LowShelf || s == Shape::HighShelf || s == Shape::TiltShelf
        || s == Shape::BandPass || s == Shape::AllPass;
}

namespace range
{
constexpr double kFreqMin = 10.0, kFreqMax = 30000.0;
constexpr double kGainMin = -30.0, kGainMax = 30.0;
constexpr double kQMin = 0.1, kQMax = 40.0;
constexpr double kSlopeMin = 0.0, kSlopeMax = 96.0;
constexpr double kButterworthQ = 0.70710678118654752;
constexpr double kDesignNyquistFraction = 0.49;
} // namespace range

struct BandParams
{
    bool enabled = false;
    Shape shape = Shape::Bell;
    double freqHz = 1000.0;
    double gainDb = 0.0;
    double q = 1.0;
    double slopeDbOct = 12.0;

    bool operator== (const BandParams& o) const noexcept
    {
        return enabled == o.enabled && shape == o.shape && freqHz == o.freqHz && gainDb == o.gainDb && q == o.q && slopeDbOct == o.slopeDbOct;
    }
    bool operator!= (const BandParams& o) const noexcept { return ! (*this == o); }
};

/** Clamp every field into its legal range. */
inline BandParams sanitised (BandParams p) noexcept
{
    if (! std::isfinite (p.freqHz)) p.freqHz = 1000.0;
    if (! std::isfinite (p.gainDb)) p.gainDb = 0.0;
    if (! std::isfinite (p.q)) p.q = 1.0;
    if (! std::isfinite (p.slopeDbOct)) p.slopeDbOct = 12.0;
    p.freqHz = std::clamp (p.freqHz, range::kFreqMin, range::kFreqMax);
    p.gainDb = std::clamp (p.gainDb, range::kGainMin, range::kGainMax);
    p.q = std::clamp (p.q, range::kQMin, range::kQMax);
    p.slopeDbOct = std::clamp (p.slopeDbOct, range::kSlopeMin, range::kSlopeMax);
    return p;
}

constexpr int kMaxSections = 24;

/** y = (b0 + b1 z^-1 + b2 z^-2) / (1 + a1 z^-1 + a2 z^-2) */
struct Biquad { double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0; };

struct SectionChain
{
    std::array<Biquad, kMaxSections> s {};
    int n = 0;
};

enum class SectionKind { General, LowPass, HighPass, BandPass, Notch, AllPass };

/** Analog section N(s)/D(s), ascending powers of s, s in rad/s. */
struct AnalogSection
{
    SectionKind kind = SectionKind::General;
    int order = 2;
    double b[3] { 1.0, 0.0, 0.0 };
    double a[3] { 1.0, 0.0, 0.0 };
    double wRef = 1.0;       // rad/s, magnitude-match frequency
    bool inverse = false;    // analog H = D/N (exact reciprocal of the boost, used for cuts)
};

struct AnalogChain
{
    std::array<AnalogSection, kMaxSections> s {};
    int n = 0;
};

/** Analog prototype of a band at sample rate fs (fs only enters through the frequency clamp). */
AnalogChain designAnalog (const BandParams& p, double fs);
/** Analog-matched digital realisation (minimum phase). */
SectionChain digitise (const AnalogChain& chain, double fs);
inline SectionChain designBand (const BandParams& p, double fs) { return digitise (designAnalog (p, fs), fs); }

std::complex<double> digitalResponse (const SectionChain& chain, double hz, double fs);
inline double toDb (std::complex<double> h) { return 20.0 * std::log10 (std::max (std::abs (h), 1e-300)); }

} // namespace linus::fx::geq
