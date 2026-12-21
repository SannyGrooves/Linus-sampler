#include "fx/geq/GeqFilterDesign.h"

// Ported from GeneralEQ-24B-Pro Source/DSP/FilterDesign.cpp (unchanged maths; namespace and band model trimmed).

namespace linus::fx::geq
{

const char* shapeName (Shape s) noexcept
{
    switch (s)
    {
        case Shape::Bell:      return "Bell";
        case Shape::LowShelf:  return "Low Shelf";
        case Shape::LowCut:    return "Low Cut";
        case Shape::HighShelf: return "High Shelf";
        case Shape::HighCut:   return "High Cut";
        case Shape::Notch:     return "Notch";
        case Shape::BandPass:  return "Band Pass";
        case Shape::TiltShelf: return "Tilt Shelf";
        case Shape::FlatTilt:  return "Flat Tilt";
        case Shape::AllPass:   return "All Pass";
        default:               return "?";
    }
}

namespace
{
constexpr double kPi = 3.14159265358979323846;
using cd = std::complex<double>;

double clampd (double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

// ---------------------------------------------------------------------------------------------
// Pole lists (Butterworth, and the fractional-order pole morph used for continuous cut slopes)
// ---------------------------------------------------------------------------------------------
struct PoleDen { int order = 1; double a1 = 0.0, a0 = 1.0; };   // 1: s + a0    2: s^2 + a1 s + a0
struct PoleList { std::array<PoleDen, 20> d {}; int n = 0; };

void pushReal (PoleList& l, double a0) { l.d[(size_t) l.n++] = PoleDen { 1, 0.0, a0 }; }
void pushPair (PoleList& l, double theta, double radius = 1.0) { l.d[(size_t) l.n++] = PoleDen { 2, 2.0 * radius * std::cos (theta), radius * radius }; }

// Radius of the pole entering from infinity while alpha goes 0 -> 1: adds 12.3*a dB at 4*fc, r(1) = 1, r(0) = inf.
double enteringPoleRadius (double a) { return 4.0 / std::sqrt (std::max (std::pow (17.0, a) - 1.0, 1e-300)); }

// Pairs sorted by descending angle (highest Q first), the real pole / split pair last, so section slots keep
// their meaning while the slope is swept and filter states carry over without clicks.
PoleList butterworthPoles (int N)
{
    PoleList l;
    if (N <= 0) return l;
    N = std::min (N, 16);
    for (int k = N / 2; k >= 1; --k)
        pushPair (l, ((N % 2 == 1) ? (double) k : (double) k - 0.5) * kPi / (double) N);
    if (N % 2 == 1) pushReal (l, 1.0);
    return l;
}

PoleList morphedPoles (double n)
{
    n = clampd (n, 0.0, 16.0);
    const int N = (int) std::floor (n);
    const double alpha = n - (double) N;
    if (alpha < 1e-9 || N >= 16) return butterworthPoles (N);

    PoleList l;
    if (N % 2 == 0)
    {
        const int m = N / 2;
        for (int j = m - 1; j >= 0; --j)
        {
            const double t0 = (j + 0.5) * kPi / (double) N;
            const double t1 = (j + 1.0) * kPi / (double) (N + 1);
            pushPair (l, t0 + alpha * (t1 - t0));
        }
        pushReal (l, enteringPoleRadius (alpha));
    }
    else
    {
        const int m = (N - 1) / 2;
        for (int j = m - 1; j >= 0; --j)
        {
            const double t0 = (j + 1.0) * kPi / (double) N;
            const double t1 = (j + 1.5) * kPi / (double) (N + 1);
            pushPair (l, t0 + alpha * (t1 - t0));
        }
        const double meet = (N == 1) ? 1.5 : 1.3;
        if (alpha < 0.5)
        {
            const double beta = 2.0 * alpha;
            const double p1 = 1.0 + (meet - 1.0) * beta * beta * beta;
            const double p2 = enteringPoleRadius (beta) * meet;
            l.d[(size_t) l.n++] = PoleDen { 2, p1 + p2, p1 * p2 };
        }
        else
        {
            const double g = 2.0 * alpha - 1.0;
            const double thetaEnd = 0.5 * kPi / (double) (N + 1);
            pushPair (l, g * thetaEnd, meet + (1.0 - meet) * g);
        }
    }
    return l;
}

// ---------------------------------------------------------------------------------------------
// Analog chain helpers
// ---------------------------------------------------------------------------------------------
void scaleToHz (AnalogSection& s, double w)
{
    double p = 1.0;
    for (int i = 0; i < 3; ++i) { s.b[i] /= p; s.a[i] /= p; p *= w; }
    s.wRef *= w;
}

void push (AnalogChain& c, const AnalogSection& s) { if (c.n < kMaxSections) c.s[(size_t) c.n++] = s; }

int highestQIndex (const PoleList& l)
{
    int idx = -1;
    double best = 0.0;
    for (int i = 0; i < l.n; ++i)
    {
        const auto& d = l.d[(size_t) i];
        if (d.order != 2 || d.a1 <= 1e-12) continue;
        const double q = std::sqrt (d.a0) / d.a1;
        if (q > best) { best = q; idx = i; }
    }
    return idx;
}

/** Q scaling of the highest-Q section; fades in between order 1.5 and 2. */
double qFactor (double userQ, double order)
{
    const double sQ = range::kButterworthQ / std::max (userQ, 1e-3);
    const double w = clampd ((order - 1.5) / 0.5, 0.0, 1.0);
    return 1.0 + (sQ - 1.0) * w;
}

void addCut (AnalogChain& c, bool lowCut, double slopeDbOct, double userQ, double fc)
{
    const double n = slopeDbOct / 6.0;
    if (n < 1e-6) return;
    PoleList pl = morphedPoles (n);
    const int hq = highestQIndex (pl);
    if (hq >= 0) pl.d[(size_t) hq].a1 *= qFactor (userQ, n);

    const double wc = 2.0 * kPi * fc;
    for (int i = 0; i < pl.n; ++i)
    {
        const auto& d = pl.d[(size_t) i];
        AnalogSection s;
        s.order = d.order;
        if (! lowCut)
        {
            s.kind = d.order == 2 ? SectionKind::LowPass : SectionKind::General;
            s.b[0] = d.a0;
            s.a[0] = d.a0;
            s.a[1] = d.order == 2 ? d.a1 : 1.0;
            s.a[2] = d.order == 2 ? 1.0 : 0.0;
            s.wRef = std::sqrt (d.a0);
        }
        else
        {
            s.kind = d.order == 2 ? SectionKind::HighPass : SectionKind::General;
            s.b[0] = 0.0;
            if (d.order == 2) { s.b[2] = 1.0; s.a[0] = 1.0 / d.a0; s.a[1] = d.a1 / d.a0; s.a[2] = 1.0; }
            else              { s.b[1] = 1.0; s.a[0] = 1.0 / d.a0; s.a[1] = 1.0; }
            s.wRef = 1.0 / std::sqrt (d.a0);
        }
        scaleToHz (s, wc);
        push (c, s);
    }
}

/** Butterworth shelf of integer order n. The sign of gDb selects boost / exact-inverse cut. */
void addShelf (AnalogChain& c, bool high, double gDb, int n, double userQ, double fc)
{
    if (std::abs (gDb) < 1e-9) return;
    n = std::clamp (n, 1, 16);
    const double gb = std::pow (10.0, std::abs (gDb) / 20.0);
    const double rz = std::pow (gb, 1.0 / (double) n);
    PoleList pl = butterworthPoles (n);
    const int hq = highestQIndex (pl);
    const double qf = qFactor (userQ, (double) n);
    const double wc = 2.0 * kPi * fc;

    for (int i = 0; i < pl.n; ++i)
    {
        const auto& d = pl.d[(size_t) i];
        const double f = (i == hq) ? qf : 1.0;
        double num[3] {}, den[3] {};
        if (d.order == 1) { num[0] = rz; num[1] = 1.0; den[0] = 1.0; den[1] = 1.0; }
        else
        {
            num[0] = rz * rz; num[1] = rz * d.a1 * f; num[2] = 1.0;
            den[0] = 1.0;     den[1] = d.a1 * f;      den[2] = 1.0;
        }
        if (high)
        {
            if (d.order == 1) { std::swap (num[0], num[1]); std::swap (den[0], den[1]); }
            else              { std::swap (num[0], num[2]); std::swap (den[0], den[2]); }
        }
        AnalogSection s;
        s.kind = SectionKind::General;
        s.order = d.order;
        for (int k = 0; k < 3; ++k) { s.b[k] = num[k]; s.a[k] = den[k]; }
        s.inverse = gDb < 0.0;
        s.wRef = 1.0;
        scaleToHz (s, wc);
        push (c, s);
    }
}

double magAtW (const AnalogSection& s, double w)
{
    const cd jw (0.0, w);
    const cd N = s.b[0] + s.b[1] * jw + s.b[2] * jw * jw;
    const cd D = s.a[0] + s.a[1] * jw + s.a[2] * jw * jw;
    return std::abs (N) / std::abs (D);
}
} // namespace

// ---------------------------------------------------------------------------------------------
// designAnalog
// ---------------------------------------------------------------------------------------------
AnalogChain designAnalog (const BandParams& pin, double fs)
{
    const BandParams p = sanitised (pin);
    AnalogChain c;
    const double fmax = range::kDesignNyquistFraction * fs;
    const double f0 = std::min (p.freqHz, fmax);
    const double w0 = 2.0 * kPi * f0;
    const int shelfOrder = std::clamp ((int) std::lround (p.slopeDbOct / 6.0), 1, 16);

    switch (p.shape)
    {
        case Shape::Bell:
        {
            if (std::abs (p.gainDb) < 1e-9) break;
            const double gb = std::pow (10.0, std::abs (p.gainDb) / 20.0);
            AnalogSection s;
            s.kind = SectionKind::General;
            s.order = 2;
            s.b[0] = 1.0; s.b[1] = gb / p.q; s.b[2] = 1.0;
            s.a[0] = 1.0; s.a[1] = 1.0 / p.q; s.a[2] = 1.0;
            s.inverse = p.gainDb < 0.0;
            s.wRef = 1.0;
            scaleToHz (s, w0);
            push (c, s);
            break;
        }
        case Shape::LowShelf:  addShelf (c, false, p.gainDb, shelfOrder, p.q, f0); break;
        case Shape::HighShelf: addShelf (c, true, p.gainDb, shelfOrder, p.q, f0); break;
        case Shape::LowCut:    addCut (c, true, p.slopeDbOct, p.q, f0); break;
        case Shape::HighCut:   addCut (c, false, p.slopeDbOct, p.q, f0); break;
        case Shape::Notch:
        {
            AnalogSection s;
            s.kind = SectionKind::Notch;
            s.order = 2;
            s.b[0] = 1.0; s.b[2] = 1.0;
            s.a[0] = 1.0; s.a[1] = 1.0 / p.q; s.a[2] = 1.0;
            s.wRef = 1.0;
            scaleToHz (s, w0);
            push (c, s);
            break;
        }
        case Shape::BandPass:
        {
            AnalogSection s;
            s.kind = SectionKind::General;
            s.order = 2;
            s.b[0] = 0.0;
            s.b[1] = 1.0 / p.q;
            s.a[0] = 1.0; s.a[1] = 1.0 / p.q; s.a[2] = 1.0;
            s.wRef = 1.0;
            scaleToHz (s, w0);
            push (c, s);
            const double extra = std::max (0.0, p.slopeDbOct / 6.0 - 1.0);
            if (extra > 1e-6)
            {
                const double k = 0.5 / p.q + std::sqrt (1.0 + 0.25 / (p.q * p.q));
                addCut (c, true, extra * 6.0, range::kButterworthQ, std::max (f0 / k, 1.0));
                addCut (c, false, extra * 6.0, range::kButterworthQ, std::min (f0 * k, fmax));
            }
            break;
        }
        case Shape::TiltShelf:   // positive gain = brighter
            addShelf (c, false, -0.5 * p.gainDb, shelfOrder, p.q, f0);
            addShelf (c, true, +0.5 * p.gainDb, shelfOrder, p.q, f0);
            break;
        case Shape::FlatTilt:
        {
            if (std::abs (p.gainDb) < 1e-9) break;
            const double m = p.gainDb / 10.0;                // dB per octave
            const double rho = std::pow (10.0, -m / 20.0);
            const int first = c.n;
            for (int k = -6; k <= 6; ++k)
            {
                AnalogSection s;
                s.kind = SectionKind::General;
                s.order = 1;
                const double pk = w0 * std::pow (2.0, (double) k);
                s.b[0] = rho * pk; s.b[1] = 1.0;
                s.a[0] = pk;       s.a[1] = 1.0;
                s.wRef = w0;
                push (c, s);
            }
            double ref = 1.0;
            for (int i = first; i < c.n; ++i) ref *= magAtW (c.s[(size_t) i], w0);
            c.s[(size_t) first].b[0] /= ref;   // |H(f0)| = 1
            c.s[(size_t) first].b[1] /= ref;
            break;
        }
        case Shape::AllPass:
        {
            if (p.slopeDbOct < 12.0)
            {
                AnalogSection s;
                s.kind = SectionKind::AllPass;
                s.order = 1;
                s.b[0] = -1.0; s.b[1] = 1.0;
                s.a[0] = 1.0;  s.a[1] = 1.0;
                s.wRef = 1.0;
                scaleToHz (s, w0);
                push (c, s);
            }
            else
            {
                const int k = std::clamp ((int) std::floor (p.slopeDbOct / 12.0), 1, 8);
                for (int i = 0; i < k; ++i)
                {
                    AnalogSection s;
                    s.kind = SectionKind::AllPass;
                    s.order = 2;
                    s.b[0] = 1.0; s.b[1] = -1.0 / p.q; s.b[2] = 1.0;
                    s.a[0] = 1.0; s.a[1] = 1.0 / p.q;  s.a[2] = 1.0;
                    s.wRef = 1.0;
                    scaleToHz (s, w0);
                    push (c, s);
                }
            }
            break;
        }
        default: break;
    }
    return c;
}

// ---------------------------------------------------------------------------------------------
// Responses
// ---------------------------------------------------------------------------------------------
static cd biquadResponse (const Biquad& q, double w)
{
    const cd z1 = std::polar (1.0, -w);
    const cd z2 = z1 * z1;
    return (q.b0 + q.b1 * z1 + q.b2 * z2) / (1.0 + q.a1 * z1 + q.a2 * z2);
}

std::complex<double> digitalResponse (const SectionChain& chain, double hz, double fs)
{
    const double w = 2.0 * kPi * hz / fs;
    cd h (1.0, 0.0);
    for (int i = 0; i < chain.n; ++i) h *= biquadResponse (chain.s[(size_t) i], w);
    return h;
}

// ---------------------------------------------------------------------------------------------
// Digitisation: matched poles, numerator fitted to the analog magnitude at DC, Nyquist and wRef
// ---------------------------------------------------------------------------------------------
namespace
{
double analogMag2 (const AnalogSection& s, double w)
{
    const double nr = s.b[0] - s.b[2] * w * w, ni = s.b[1] * w;
    const double dr = s.a[0] - s.a[2] * w * w, di = s.a[1] * w;
    const double d2 = dr * dr + di * di;
    return d2 > 0.0 ? (nr * nr + ni * ni) / d2 : 0.0;
}

double digitalDen2 (double a1, double a2, double w)
{
    const cd z1 = std::polar (1.0, -w);
    return std::norm (1.0 + a1 * z1 + a2 * z1 * z1);
}

/** Keep |N(e^jw)| but move zeros inside the unit circle (so the exact inverse used for cuts is stable). */
void reflectZeros (Biquad& q)
{
    constexpr double kMaxZeroRadius = 1.0 - 1e-9;
    if (std::abs (q.b0) < 1e-12) return;
    const double c1 = q.b1 / q.b0, c2 = q.b2 / q.b0;
    const double disc = c1 * c1 - 4.0 * c2;
    double gain = 1.0, n1 = c1, n2 = c2;
    if (disc >= 0.0)
    {
        const double r = std::sqrt (disc);
        double z1 = 0.5 * (-c1 + r), z2 = 0.5 * (-c1 - r);
        bool changed = false;
        for (double* z : { &z1, &z2 })
        {
            if (std::abs (*z) > 1.0) { gain *= std::abs (*z); *z = 1.0 / *z; changed = true; }
            if (std::abs (*z) > kMaxZeroRadius) { *z *= kMaxZeroRadius / std::abs (*z); changed = true; }
        }
        if (! changed) return;
        n1 = -(z1 + z2);
        n2 = z1 * z2;
    }
    else
    {
        double c2m = c2;
        if (c2 > 1.0) { gain = c2; n1 = c1 / c2; c2m = 1.0 / c2; }
        else n1 = c1;
        const double rad = std::sqrt (c2m);
        if (rad > kMaxZeroRadius)
        {
            const double k = kMaxZeroRadius / rad;
            n1 *= k;
            c2m *= k * k;
        }
        else if (c2 <= 1.0) return;
        n2 = c2m;
    }
    q.b0 *= gain;
    q.b1 = q.b0 * n1;
    q.b2 = q.b0 * n2;
}

Biquad digitiseSection (const AnalogSection& s, double fs);

Biquad digitiseInverse (const AnalogSection& sIn, double fs)
{
    AnalogSection boost = sIn;
    boost.inverse = false;
    const Biquad q = digitiseSection (boost, fs);
    Biquad r;
    const double ib = 1.0 / q.b0;
    r.b0 = ib;
    r.b1 = q.a1 * ib;
    r.b2 = q.a2 * ib;
    r.a1 = q.b1 * ib;
    r.a2 = q.b2 * ib;
    return r;
}

Biquad digitiseSection (const AnalogSection& s, double fs)
{
    if (s.inverse) return digitiseInverse (s, fs);
    const double T = 1.0 / fs;
    Biquad q;

    // denominator: matched poles z = exp(p T)
    if (s.order == 1)
    {
        q.a1 = -std::exp ((-s.a[0] / s.a[1]) * T);
        q.a2 = 0.0;
    }
    else
    {
        const double A = s.a[2], B = s.a[1], C = s.a[0];
        const double disc = B * B - 4.0 * A * C;
        if (disc < 0.0)
        {
            const double re = -B / (2.0 * A), im = std::sqrt (-disc) / (2.0 * A);
            const double e = std::exp (re * T);
            q.a1 = -2.0 * e * std::cos (im * T);
            q.a2 = e * e;
        }
        else
        {
            const double r = std::sqrt (disc);
            const double z1 = std::exp (((-B + r) / (2.0 * A)) * T);
            const double z2 = std::exp (((-B - r) / (2.0 * A)) * T);
            q.a1 = -(z1 + z2);
            q.a2 = z1 * z2;
        }
    }

    // numerator
    const double wNyq = kPi / T;
    const double wd = std::min (s.wRef, 0.9 * kPi / T);
    const double M0 = analogMag2 (s, 0.0);
    const double Mn = analogMag2 (s, wNyq);
    const double Mw = analogMag2 (s, wd);
    const double om = wd * T;
    const double phi1 = std::sin (0.5 * om) * std::sin (0.5 * om);
    const double phi0 = 1.0 - phi1;
    const double phi2 = 4.0 * phi0 * phi1;
    const double A0 = (1.0 + q.a1 + q.a2) * (1.0 + q.a1 + q.a2);
    const double A1 = (1.0 - q.a1 + q.a2) * (1.0 - q.a1 + q.a2);
    const double Dw = digitalDen2 (q.a1, q.a2, om);

    if (s.kind == SectionKind::AllPass)
    {
        if (s.order == 1) { q.b0 = q.a1; q.b1 = 1.0; q.b2 = 0.0; }
        else { q.b0 = q.a2; q.b1 = q.a1; q.b2 = 1.0; }
        return q;
    }

    if (s.order == 1)
    {
        const double W0 = std::sqrt (M0), W1 = std::sqrt (Mn);
        q.b0 = 0.5 * (W0 * (1.0 + q.a1) + W1 * (1.0 - q.a1));
        q.b1 = 0.5 * (W0 * (1.0 + q.a1) - W1 * (1.0 - q.a1));
        q.b2 = 0.0;
        if (std::abs (q.b1) > std::abs (q.b0)) std::swap (q.b0, q.b1);   // same |H|, minimum phase
        return q;
    }

    switch (s.kind)
    {
        case SectionKind::LowPass:
        {
            const double B0 = M0 * A0;
            double B1 = phi1 > 1e-18 ? (Mw * Dw - B0 * phi0) / phi1 : B0;
            if (B1 < 0.0) B1 = 0.0;
            q.b0 = 0.5 * (std::sqrt (B0) + std::sqrt (B1));
            q.b1 = std::sqrt (B0) - q.b0;
            q.b2 = 0.0;
            break;
        }
        case SectionKind::HighPass:
        {
            const double g = phi1 > 1e-18 ? std::sqrt (Mw * Dw) / (4.0 * phi1) : 0.0;
            q.b0 = g; q.b1 = -2.0 * g; q.b2 = g;
            break;
        }
        case SectionKind::BandPass:
        {
            const double g = std::sqrt (Mw * Dw) / (4.0 * std::sqrt (std::max (phi0 * phi1, 1e-18)));
            q.b0 = g; q.b1 = 0.0; q.b2 = -g;
            break;
        }
        case SectionKind::Notch:
        {
            const double g = phi1 > 1e-18 ? std::sqrt (M0 * A0) / (4.0 * phi1) : 0.0;
            q.b0 = g; q.b1 = -2.0 * g * std::cos (om); q.b2 = g;
            break;
        }
        case SectionKind::General:
        case SectionKind::AllPass:
        default:
        {
            const double B0 = M0 * A0;
            const double B1 = Mn * A1;
            const double B2 = phi2 > 1e-12 ? (Mw * Dw - B0 * phi0 - B1 * phi1) / phi2 : 0.0;
            const double W0 = std::sqrt (B0), W1 = std::sqrt (B1);
            const double S = 0.5 * (W0 + W1);
            q.b1 = 0.5 * (W0 - W1);
            const double discRaw = S * S + B2;
            double r;
            if (discRaw >= 0.0) r = std::sqrt (discRaw);
            else
            {
                // Infeasible near Nyquist: fall back to zeros of radius 0.95 instead of zeros on the unit circle.
                constexpr double rho2 = 0.95 * 0.95;
                r = S * (1.0 - rho2) / (1.0 + rho2);
            }
            q.b0 = 0.5 * (S + r);
            q.b2 = 0.5 * (S - r);
            reflectZeros (q);
            break;
        }
    }
    return q;
}
} // namespace

SectionChain digitise (const AnalogChain& chain, double fs)
{
    SectionChain out;
    for (int i = 0; i < chain.n; ++i) out.s[(size_t) out.n++] = digitiseSection (chain.s[(size_t) i], fs);
    return out;
}

} // namespace linus::fx::geq
