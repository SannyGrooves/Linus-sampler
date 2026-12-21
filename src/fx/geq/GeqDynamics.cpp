#include "fx/geq/GeqDynamics.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>

namespace linus::fx::geq
{
double dynSoftKnee (double x) noexcept
{
    const double h = 0.5 * kDynKneeDb;
    if (x <= -h) return 0.0;
    if (x >= h) return x;
    const double t = x + h;
    return t * t / (2.0 * kDynKneeDb);
}

double dynGainFactor (double levelDb, double thresholdDb, double ratio, double rangeDb) noexcept
{
    const double r = std::abs (rangeDb);
    if (r < 1e-9) return 0.0;
    const double slope = 1.0 - 1.0 / std::max (ratio, 1.0);
    return std::clamp (dynSoftKnee (levelDb - thresholdDb) * slope / r, 0.0, 1.0);
}

bool shapeSupportsDynamics (Shape s) noexcept
{
    return s == Shape::Bell || s == Shape::LowShelf || s == Shape::HighShelf || s == Shape::FlatTilt;
}

DynParams sanitised (DynParams p) noexcept
{
    const DynParams d;
    auto fix = [] (double v, double lo, double hi, double def) { return std::isfinite (v) ? std::clamp (v, lo, hi) : def; };
    p.thresholdDb = fix (p.thresholdDb, dynrange::kThresholdMin, dynrange::kThresholdMax, d.thresholdDb);
    p.rangeDb = fix (p.rangeDb, dynrange::kRangeMin, dynrange::kRangeMax, d.rangeDb);
    p.ratio = fix (p.ratio, dynrange::kRatioMin, dynrange::kRatioMax, d.ratio);
    p.attackMs = fix (p.attackMs, dynrange::kAttackMinMs, dynrange::kAttackMaxMs, d.attackMs);
    p.releaseMs = fix (p.releaseMs, dynrange::kReleaseMinMs, dynrange::kReleaseMaxMs, d.releaseMs);
    return p;
}

void DynBand::prepare (double sampleRate) noexcept
{
    fs = sampleRate > 0.0 ? sampleRate : 48000.0;
    designed = false;
    reset();
}

void DynBand::reset() noexcept
{
    std::memset (z, 0, sizeof (z));
    pw[0] = pw[1] = 0.0;
    off = 0.0;
    level = -120.0;
    running = false;
}

void DynBand::design() noexcept
{
    // RBJ 2nd-order sections, as in DynamicsBank::design(): 0 low-pass, 1 high-pass, 2 band-pass with 0 dB peak
    auto rbj = [this] (double f, double qq, int type)
    {
        const double fc = std::clamp (f, 5.0, 0.45 * fs);
        const double w0 = 2.0 * std::numbers::pi * fc / fs, cw = std::cos (w0), sw = std::sin (w0);
        const double alpha = sw / (2.0 * qq), a0 = 1.0 + alpha;
        Sec c;
        if (type == 0) { c.b0 = (1.0 - cw) / 2.0; c.b1 = 1.0 - cw; c.b2 = c.b0; }
        else if (type == 1) { c.b0 = (1.0 + cw) / 2.0; c.b1 = -(1.0 + cw); c.b2 = c.b0; }
        else { c.b0 = alpha; c.b1 = 0.0; c.b2 = -alpha; }
        c.a1 = -2.0 * cw; c.a2 = 1.0 - alpha;
        c.b0 /= a0; c.b1 /= a0; c.b2 /= a0; c.a1 /= a0; c.a2 /= a0;
        return c;
    };
    if (shape == Shape::LowShelf) sec = rbj (freq, range::kButterworthQ, 0);
    else if (shape == Shape::HighShelf) sec = rbj (freq, range::kButterworthQ, 1);
    else sec = rbj (freq, shape == Shape::FlatTilt ? 0.5 : std::clamp (q, range::kQMin, range::kQMax), 2);
    designed = true;
}

void DynBand::setTrigger (Shape s, double freqHz, double qq) noexcept
{
    if (designed && s == shape && freqHz == freq && qq == q) return;
    shape = s; freq = freqHz; q = qq;
    design();
}

double DynBand::process (const float* left, const float* right, int n, const DynParams& p, bool active) noexcept
{
    if (! active)
    {
        if (off != 0.0)
        {
            off *= std::exp (-(double) n / (0.030 * fs));
            if (std::abs (off) < 1e-5) off = 0.0;
        }
        if (running)
        {
            std::memset (z, 0, sizeof (z));
            pw[0] = pw[1] = 0.0;
            level = -120.0;
            running = false;
        }
        return off;
    }
    running = true;

    // power detector, time constant 2..30 ms depending on the band frequency (DynamicsBank::step)
    const double tauDet = std::clamp (3000.0 / std::max (freq, 1.0), 2.0, 30.0) * 1e-3;
    const double ad = 1.0 - std::exp (-1.0 / (tauDet * fs));
    const float* in[2] = { left, right };
    for (int c = 0; c < 2; ++c)
    {
        double pwc = pw[c];
        double z0 = z[c][0], z1 = z[c][1];
        const float* x = in[c];
        for (int i = 0; i < n; ++i)
        {
            const double t = x[i];
            const double y = sec.b0 * t + z0;
            z0 = sec.b1 * t - sec.a1 * y + z1;
            z1 = sec.b2 * t - sec.a2 * y;
            pwc += ad * (y * y - pwc);
        }
        z[c][0] = z0; z[c][1] = z1;
        pw[c] = pwc < 1.0e-30 ? 0.0 : pwc;
    }
    level = 10.0 * std::log10 (2.0 * std::max (pw[0], pw[1]) + 1e-12);

    const double target = p.rangeDb * dynGainFactor (level, p.thresholdDb, p.ratio, p.rangeDb);
    const double tau = (std::abs (target) > std::abs (off) ? p.attackMs : p.releaseMs) * 1e-3;
    const double a = 1.0 - std::exp (-(double) n / (std::max (tau, 1e-5) * fs));
    off += a * (target - off);
    return off;
}

} // namespace linus::fx::geq
