// Master EQ (GeneralEQ-24B filter design), R3 Verb (R3Verb core) and Groove Delay (Dynamic Groove Delay core).

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "control/Sampler.h"
#include "fx/r3/R3Dsp.h"
#include "session/Session.h"
#include "support/AllocGuard.h"

#include <cmath>
#include <limits>

using namespace linus;
using Catch::Matchers::WithinAbs;
using fx::geq::Shape;

namespace
{
constexpr double kFs = 48000.0;

void fillSine (juce::AudioBuffer<float>& b, double hz, float amp = 0.25f)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            b.setSample (c, i, amp * (float) std::sin (2.0 * juce::MathConstants<double>::pi * hz * i / kFs));
}

/** Runs the master EQ over the buffer in 512-sample blocks (like the engine). */
void runEq (MasterEq& eq, juce::AudioBuffer<float>& b)
{
    for (int start = 0; start < b.getNumSamples(); start += 512)
    {
        const int n = juce::jmin (512, b.getNumSamples() - start);
        eq.process (b.getWritePointer (0) + start, b.getWritePointer (1) + start, n);
    }
}

/** Peak of channel 0 over the second half of the buffer (filters settled). */
float settledPeak (const juce::AudioBuffer<float>& b) { return b.getMagnitude (0, b.getNumSamples() / 2, b.getNumSamples() / 2); }

double gainDbAt (MasterEq& eq, double hz, float amp = 0.25f)
{
    eq.prepare (kFs);
    juce::AudioBuffer<float> b (2, (int) kFs);
    fillSine (b, hz, amp);
    runEq (eq, b);
    return juce::Decibels::gainToDecibels ((double) settledPeak (b) / amp);
}

bool allFinite (const juce::AudioBuffer<float>& b, float limit)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (c, i)) || std::abs (b.getSample (c, i)) > limit) return false;
    return true;
}

void processFx (EffectInstance& fx, juce::AudioBuffer<float>& b, int block = 512)
{
    for (int start = 0; start < b.getNumSamples(); start += block)
        fx.process (b.getWritePointer (0) + start, b.getWritePointer (1) + start, juce::jmin (block, b.getNumSamples() - start));
}

double energy (const juce::AudioBuffer<float>& b, int ch, int start, int num)
{
    double e = 0.0;
    for (int i = start; i < start + num; ++i) e += (double) b.getSample (ch, i) * b.getSample (ch, i);
    return e;
}
} // namespace

// ------------------------------------------------------------------------------------------------
// Master EQ
// ------------------------------------------------------------------------------------------------

TEST_CASE ("Master EQ: flat by default and bit-exact", "[fx][mastereq]")
{
    MasterEq eq;
    eq.prepare (kFs);
    CHECK_FALSE (eq.isActive());

    juce::Random rng (7);
    juce::AudioBuffer<float> b (2, 4096);
    for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, rng.nextFloat() * 2.0f - 1.0f);
    juce::AudioBuffer<float> ref (b);
    runEq (eq, b);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            REQUIRE (b.getSample (c, i) == ref.getSample (c, i));
}

TEST_CASE ("Master EQ: bands do what the curve shows", "[fx][mastereq]")
{
    MasterEq eq;

    SECTION ("bell boost at its centre")
    {
        auto p = eq.getBand (2);
        p.freqHz = 1000.0; p.gainDb = 6.0; p.q = 1.0;
        eq.setBand (2, p);
        CHECK (eq.isActive());
        CHECK_THAT (eq.curve (kFs).totalDb (1000.0), WithinAbs (6.0, 0.05));
        CHECK_THAT (gainDbAt (eq, 1000.0), WithinAbs (6.0, 0.15));
        CHECK_THAT (gainDbAt (eq, 100.0), WithinAbs (eq.curve (kFs).totalDb (100.0), 0.15));
    }
    SECTION ("bell cut is the exact inverse")
    {
        auto p = eq.getBand (3);
        p.freqHz = 3000.0; p.gainDb = -9.0; p.q = 2.0;
        eq.setBand (3, p);
        CHECK_THAT (eq.curve (kFs).totalDb (3000.0), WithinAbs (-9.0, 0.05));
        CHECK_THAT (gainDbAt (eq, 3000.0), WithinAbs (-9.0, 0.2));
    }
    SECTION ("low cut, 24 dB/oct")
    {
        auto p = eq.getBand (0);
        p.enabled = true; p.freqHz = 200.0; p.slopeDbOct = 24.0;
        eq.setBand (0, p);
        CHECK (gainDbAt (eq, 50.0) < -40.0);                     // two octaves below: about -48 dB
        CHECK_THAT (gainDbAt (eq, 2000.0), WithinAbs (0.0, 0.1));
    }
    SECTION ("shelves and output trim")
    {
        auto p = eq.getBand (4);
        p.gainDb = 4.0; p.freqHz = 4000.0;
        eq.setBand (4, p);
        eq.outputGainDb.store (-6.0f);
        CHECK_THAT (gainDbAt (eq, 15000.0), WithinAbs (-2.0, 0.3));
        CHECK_THAT (gainDbAt (eq, 100.0), WithinAbs (-6.0, 0.2));
    }
    SECTION ("EQ out bypasses everything")
    {
        auto p = eq.getBand (2);
        p.gainDb = 12.0;
        eq.setBand (2, p);
        eq.on.store (false);
        CHECK_FALSE (eq.isActive());
        CHECK_THAT (gainDbAt (eq, 400.0), WithinAbs (0.0, 0.01));
    }
}

TEST_CASE ("Master EQ: parameter moves are smooth and stay stable", "[fx][mastereq]")
{
    MasterEq eq;
    eq.prepare (kFs);
    juce::AudioBuffer<float> b (2, 512);
    float maxJump = 0.0f, prev = 0.0f;
    int n = 0;
    juce::Random rng (3);
    for (int block = 0; block < 400; ++block)
    {
        if (block % 20 == 0)
        {
            for (int band = 0; band < MasterEq::kNumBands; ++band)
            {
                auto p = eq.getBand (band);
                p.enabled = true;
                p.gainDb = rng.nextFloat() * 24.0 - 12.0;
                p.freqHz = 40.0 * std::pow (400.0, rng.nextDouble());
                p.q = 0.3 + rng.nextDouble() * 4.0;
                eq.setBand (band, p);
            }
        }
        fillSine (b, 110.0, 0.1f);
        for (int i = 0; i < 512; ++i)   // continue the sine across blocks
            b.setSample (0, i, 0.1f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 110.0 * (n + i) / kFs));
        n += 512;
        eq.process (b.getWritePointer (0), b.getWritePointer (1), 512);
        REQUIRE (allFinite (b, 10.0f));
        for (int i = 0; i < 512; ++i) { maxJump = juce::jmax (maxJump, std::abs (b.getSample (0, i) - prev)); prev = b.getSample (0, i); }
    }
    CHECK (maxJump < 0.2f);   // a 110 Hz sine moves < 0.01 per sample; even +-12 dB of EQ can't explain a jump this big
}

TEST_CASE ("Master EQ is on the main output and saved with the session", "[fx][mastereq][session]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Sampler a;
    a.prepare (kFs, 256);
    auto& eq = a.getEngine().masterEq;
    auto p = eq.getBand (1);
    p.shape = Shape::TiltShelf; p.gainDb = 3.5; p.freqHz = 700.0;
    eq.setBand (1, p);
    eq.outputGainDb.store (-1.5f);
    eq.on.store (false);
    fx::geq::DynParams d;
    d.on = true; d.thresholdDb = -27.0; d.rangeDb = -4.5; d.ratio = 6.0; d.attackMs = 3.0; d.releaseMs = 250.0;
    eq.setDynamics (3, d);

    auto xml = session::save (a, {}).createXml();
    REQUIRE (xml != nullptr);
    Sampler b;
    b.prepare (kFs, 256);
    session::load (b, juce::ValueTree::fromXml (*xml), true);
    const auto r = b.getEngine().masterEq.getBand (1);
    CHECK (r.shape == Shape::TiltShelf);
    CHECK_THAT (r.gainDb, WithinAbs (3.5, 1e-4));
    CHECK_THAT (r.freqHz, WithinAbs (700.0, 1e-2));
    CHECK_THAT (b.getEngine().masterEq.outputGainDb.load(), WithinAbs (-1.5, 1e-5));
    CHECK_FALSE (b.getEngine().masterEq.on.load());
    const auto rd = b.getEngine().masterEq.getDynamics (3);
    CHECK (rd.on);
    CHECK_THAT (rd.thresholdDb, WithinAbs (-27.0, 1e-4));
    CHECK_THAT (rd.rangeDb, WithinAbs (-4.5, 1e-4));
    CHECK_THAT (rd.ratio, WithinAbs (6.0, 1e-4));
    CHECK_THAT (rd.attackMs, WithinAbs (3.0, 1e-4));
    CHECK_THAT (rd.releaseMs, WithinAbs (250.0, 1e-3));
    CHECK_FALSE (b.getEngine().masterEq.getDynamics (2).on);

    // New session = flat EQ again
    b.clearAll();
    CHECK_FALSE (b.getEngine().masterEq.isActive());
    CHECK (b.getEngine().masterEq.getBand (1).shape == Shape::LowShelf);
    CHECK_FALSE (b.getEngine().masterEq.getDynamics (3).on);
}

// ------------------------------------------------------------------------------------------------
// Master EQ dynamics (GeneralEQ-24B dynamic EQ as a frequency-selective limiter)
// ------------------------------------------------------------------------------------------------

TEST_CASE ("Master EQ dynamics: gain computer matches GeneralEQ-24B", "[fx][mastereq][dynamics]")
{
    using namespace fx::geq;
    CHECK (dynSoftKnee (-10.0) == 0.0);
    CHECK (dynSoftKnee (-3.0) == 0.0);
    CHECK_THAT (dynSoftKnee (0.0), WithinAbs (0.75, 1e-12));   // (0 + 3)^2 / 12
    CHECK_THAT (dynSoftKnee (3.0), WithinAbs (3.0, 1e-12));    // knee joins the straight line
    CHECK (dynSoftKnee (10.0) == 10.0);
    CHECK_THAT (dynGainFactor (-10.0, -20.0, 20.0, -12.0), WithinAbs (10.0 * 0.95 / 12.0, 1e-12));
    CHECK (dynGainFactor (0.0, -30.0, 20.0, -12.0) == 1.0);    // capped at the range
    CHECK (dynGainFactor (-10.0, -20.0, 1.0, -12.0) == 0.0);   // 1:1 = no action
    CHECK (dynGainFactor (-10.0, -20.0, 20.0, 0.0) == 0.0);
    CHECK (shapeSupportsDynamics (Shape::Bell));
    CHECK (shapeSupportsDynamics (Shape::HighShelf));
    CHECK_FALSE (shapeSupportsDynamics (Shape::LowCut));

    DynParams wild;
    wild.rangeDb = 12.0;                 // upward ranges are not offered on the master: clamped to 0
    wild.ratio = 100.0;
    wild.attackMs = std::numeric_limits<double>::quiet_NaN();
    const auto s = sanitised (wild);
    CHECK (s.rangeDb == 0.0);
    CHECK (s.ratio == 20.0);
    CHECK (s.attackMs == DynParams {}.attackMs);
}

TEST_CASE ("Master EQ dynamics limit a loud band and leave the rest alone", "[fx][mastereq][dynamics]")
{
    MasterEq eq;
    auto p = eq.getBand (2);
    p.freqHz = 1000.0; p.q = 1.0; p.gainDb = 0.0;
    eq.setBand (2, p);
    fx::geq::DynParams d;
    d.on = true; d.thresholdDb = -20.0; d.rangeDb = -12.0; d.ratio = 20.0; d.attackMs = 1.0; d.releaseMs = 50.0;
    eq.setDynamics (2, d);
    REQUIRE (eq.isDynamic (2));
    REQUIRE (eq.isActive());

    SECTION ("over the threshold: pulled down by (1 - 1/ratio) dB per dB")
    {
        // -12 dBFS sine at the band centre: 8 dB over, 8 * 0.95 = 7.6 dB of reduction
        CHECK_THAT (gainDbAt (eq, 1000.0, 0.25f), WithinAbs (-7.6, 0.4));
        CHECK_THAT (eq.gainReductionDb (2), WithinAbs (-7.6, 0.4));
        CHECK_THAT (eq.detectorLevelDb (2), WithinAbs (-12.0, 0.4));
    }
    SECTION ("never more than the range")
    {
        CHECK_THAT (gainDbAt (eq, 1000.0, 0.7f), WithinAbs (-12.0, 0.4));   // 17 dB over, capped at -12
    }
    SECTION ("quiet material is untouched")
    {
        CHECK_THAT (gainDbAt (eq, 1000.0, 0.01f), WithinAbs (0.0, 0.05));
        CHECK (eq.gainReductionDb (2) == 0.0f);
    }
    SECTION ("other frequencies don't trigger the band")
    {
        CHECK_THAT (gainDbAt (eq, 100.0, 0.25f), WithinAbs (0.0, 0.1));   // the band-pass trigger is ~20 dB down at 100 Hz
    }
    SECTION ("stereo-linked on the louder channel")
    {
        eq.prepare (kFs);
        juce::AudioBuffer<float> b (2, (int) kFs);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float s = (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * i / kFs);
            b.setSample (0, i, 0.01f * s);   // quiet left
            b.setSample (1, i, 0.25f * s);   // loud right
        }
        runEq (eq, b);
        const double leftDb = juce::Decibels::gainToDecibels ((double) settledPeak (b) / 0.01);
        CHECK_THAT (leftDb, WithinAbs (-7.6, 0.4));
    }
    SECTION ("releases after the peak, and is bit-exact again once switched off")
    {
        eq.prepare (kFs);
        juce::AudioBuffer<float> b (2, (int) (kFs * 0.5));
        fillSine (b, 1000.0, 0.5f);
        runEq (eq, b);
        CHECK (eq.gainReductionDb (2) < -6.0f);
        fillSine (b, 1000.0, 0.005f);
        runEq (eq, b);
        CHECK (eq.gainReductionDb (2) > -0.1f);   // 50 ms release: long back by the end of 0.5 s

        d.on = false;
        eq.setDynamics (2, d);
        CHECK_FALSE (eq.isActive());
        runEq (eq, b);   // the offset releases and the (0 dB) band ramps out
        juce::Random rng (9);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 4096; ++i) b.setSample (c, i, rng.nextFloat() - 0.5f);
        juce::AudioBuffer<float> ref (b);
        runEq (eq, b);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 4096; ++i)
                REQUIRE (b.getSample (c, i) == ref.getSample (c, i));
    }
    SECTION ("a cut shape can't be dynamic")
    {
        auto cut = eq.getBand (0);
        cut.enabled = true;
        eq.setBand (0, cut);
        eq.setDynamics (0, d);
        CHECK_FALSE (eq.isDynamic (0));
    }
    SECTION ("limiting with every band moving never allocates")
    {
        for (int band = 1; band < 5; ++band) { auto bp = eq.getBand (band); bp.gainDb = 2.0; eq.setBand (band, bp); eq.setDynamics (band, d); }
        eq.prepare (kFs);
        juce::AudioBuffer<float> b (2, 512);
        juce::Random rng (4);
        test::AllocGuard::reset();
        for (int block = 0; block < 200; ++block)
        {
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) b.setSample (c, i, (rng.nextFloat() - 0.5f) * (block % 4 == 0 ? 1.5f : 0.05f));
            test::ScopedAudioThread audio;
            eq.process (b.getWritePointer (0), b.getWritePointer (1), 512);
        }
        CHECK (test::AllocGuard::audioThreadAllocations() == 0);
        REQUIRE (allFinite (b, 10.0f));
    }
}

// ------------------------------------------------------------------------------------------------
// R3 Verb
// ------------------------------------------------------------------------------------------------

TEST_CASE ("R3 Verb: decaying stereo tail that follows Time", "[fx][r3verb]")
{
    auto tailEnergy = [] (float seconds, int type)
    {
        auto fx = EffectFactory::create (EffectFactory::mainReverb, 0);
        REQUIRE (fx != nullptr);
        fx->findParam ("Type")->set ((float) type);
        fx->findParam ("Time")->set (seconds);
        fx->prepare (kFs, 512);
        juce::AudioBuffer<float> b (2, (int) (kFs * 3.0));
        b.clear();
        b.setSample (0, 0, 1.0f); b.setSample (1, 0, 1.0f);
        processFx (*fx, b);
        REQUIRE (allFinite (b, 4.0f));
        const double early = energy (b, 0, (int) (0.05 * kFs), (int) (0.25 * kFs));
        const double late = energy (b, 0, (int) (1.5 * kFs), (int) (0.25 * kFs));
        // left and right are decorrelated
        double lr = 0.0;
        for (int i = 0; i < (int) (0.5 * kFs); ++i) lr += std::abs (b.getSample (0, i) - b.getSample (1, i));
        CHECK (lr > 0.1);
        return std::pair<double, double> { early, late };
    };

    const auto shortTail = tailEnergy (0.8f, 1);
    const auto longTail = tailEnergy (5.0f, 1);
    CHECK (shortTail.first > 1.0e-4);                 // the impulse produced a reverb
    CHECK (shortTail.second < shortTail.first * 1e-3); // 0.8 s RT: 60 dB down well before 1.5 s
    CHECK (longTail.second > shortTail.second * 100.0);

    for (int type = 0; type < fx::r3::kNumReverbTypes; ++type)
        CHECK (tailEnergy (2.0f, type).first > 1.0e-4);
}

TEST_CASE ("R3 Verb: random settings and type changes stay finite", "[fx][r3verb]")
{
    auto fx = EffectFactory::create (EffectFactory::mainReverb, 0);
    fx->prepare (kFs, 512);
    juce::Random rng (11);
    juce::AudioBuffer<float> b (2, 512);
    for (int block = 0; block < 600; ++block)
    {
        if (block % 25 == 0)
            for (int p = 0; p < fx->numParams(); ++p)
            {
                auto& prm = fx->param (p);
                prm.set (prm.minValue + rng.nextFloat() * (prm.maxValue - prm.minValue));
            }
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) b.setSample (c, i, rng.nextFloat() - 0.5f);
        fx->process (b.getWritePointer (0), b.getWritePointer (1), 512);
        REQUIRE (allFinite (b, 50.0f));
    }
}

// ------------------------------------------------------------------------------------------------
// Groove Delay
// ------------------------------------------------------------------------------------------------

TEST_CASE ("Groove Delay: echo timing, feedback, invert and tempo sync", "[fx][groovedelay]")
{
    auto make = []
    {
        auto fx = EffectFactory::create (EffectFactory::mainDelay, 0);
        fx->findParam ("Time")->set (100.0f);
        fx->findParam ("Feedback")->set (50.0f);
        fx->findParam ("FB high cut")->set (20000.0f);   // filters off: exact echoes
        fx->findParam ("FB low cut")->set (20.0f);
        fx->findParam ("Direct")->set (0.0f);
        fx->prepare (kFs, 512);
        return fx;
    };
    auto impulse = [] (EffectInstance& fx, int length)
    {
        juce::AudioBuffer<float> b (2, length);
        b.clear();
        b.setSample (0, 0, 1.0f); b.setSample (1, 0, 1.0f);
        processFx (fx, b);
        return b;
    };

    SECTION ("first echo at Time, second at half level")
    {
        auto fx = make();
        auto b = impulse (*fx, 12000);
        CHECK_THAT (b.getSample (0, 4800), WithinAbs (1.0, 1e-4));
        CHECK_THAT (b.getSample (1, 4800), WithinAbs (1.0, 1e-4));
        CHECK_THAT (b.getSample (0, 9600), WithinAbs (0.5, 1e-4));
        CHECK_THAT (b.getSample (0, 100), WithinAbs (0.0, 1e-6));   // no direct signal
    }
    SECTION ("invert flips the repeats")
    {
        auto fx = make();
        fx->findParam ("FB invert")->set (1.0f);
        auto b = impulse (*fx, 12000);
        CHECK_THAT (b.getSample (0, 9600), WithinAbs (-0.5, 1e-4));
    }
    SECTION ("sync uses the host tempo")
    {
        auto fx = make();
        fx->findParam ("Sync")->set (4.0f);   // 1/4
        fx->setTempo (120.0);                // 500 ms
        auto b = impulse (*fx, 30000);
        CHECK_THAT (b.getSample (0, 24000), WithinAbs (1.0, 1e-3));
        CHECK_THAT (b.getSample (0, 4800), WithinAbs (0.0, 1e-6));
    }
    SECTION ("ducking lowers the echoes while the input is loud")
    {
        auto fx = make();
        fx->findParam ("Dynamics")->set (1.0f);
        fx->findParam ("Dyn depth")->set (90.0f);
        fx->findParam ("Feedback")->set (0.0f);
        juce::AudioBuffer<float> loud (2, (int) kFs);
        fillSine (loud, 300.0, 0.8f);
        auto ducked = loud;
        processFx (*fx, ducked);
        auto plain = make();
        plain->findParam ("Feedback")->set (0.0f);
        auto open = loud;
        processFx (*plain, open);
        CHECK (settledPeak (ducked) < settledPeak (open) * 0.5f);
    }
}

TEST_CASE ("Groove Delay: every modulation mode stays finite", "[fx][groovedelay]")
{
    auto fx = EffectFactory::create (EffectFactory::mainDelay, 0);
    fx->prepare (kFs, 512);
    juce::Random rng (5);
    juce::AudioBuffer<float> b (2, 512);
    for (int block = 0; block < 800; ++block)
    {
        if (block % 20 == 0)
        {
            for (int p = 0; p < fx->numParams(); ++p)
            {
                auto& prm = fx->param (p);
                prm.set (prm.minValue + rng.nextFloat() * (prm.maxValue - prm.minValue));
            }
            fx->setTempo (60.0 + rng.nextDouble() * 120.0);
        }
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) b.setSample (c, i, (rng.nextFloat() - 0.5f) * (block % 3 == 0 ? 1.0f : 0.01f));
        fx->process (b.getWritePointer (0), b.getWritePointer (1), 512);
        REQUIRE (allFinite (b, 50.0f));
    }
}

TEST_CASE ("R3 Verb, Groove Delay and the master EQ never allocate on the audio thread", "[fx][realtime][KI-1]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Sampler s;
    s.prepare (kFs, 256);
    const int ch = s.addChannel().value;
    const int send = s.createFxSend (ch, 91).value;
    const int chain = s.addChain().value;
    const int rev = s.createEffect (EffectFactory::mainReverb).value;
    const int del = s.createEffect (EffectFactory::mainDelay).value;
    s.appendChainEffect (chain, del);
    s.appendChainEffect (chain, rev);
    s.setFxSendEffect (ch, send, chain, 0);
    s.setFxSendLevel (ch, send, 0.5f);

    // Everything that switches DSP paths on: tempo sync, all three modulators, dynamics, a full EQ.
    auto* d = s.getEffect (del);
    for (auto* name : { "Delay mod", "Pan mod" }) d->findParam (name)->set (3.0f);   // Envelope
    d->findParam ("Dynamics")->set (2.0f);
    d->findParam ("Sync")->set (3.0f);
    d->findParam ("FB low cut")->set (200.0f);
    auto& eq = s.getEngine().masterEq;
    for (int b = 0; b < MasterEq::kNumBands; ++b)
    {
        auto p = eq.getBand (b);
        p.enabled = true;
        p.gainDb = 3.0;
        eq.setBand (b, p);
    }
    eq.outputGainDb.store (-2.0f);

    constexpr int block = 256;
    juce::AudioBuffer<float> buf (kNumOutputBuses * 2, block);
    std::array<std::array<float*, 2>, kNumOutputBuses> outs {};
    for (int b = 0; b < kNumOutputBuses; ++b) outs[(size_t) b] = { buf.getWritePointer (b * 2), buf.getWritePointer (b * 2 + 1) };
    juce::MidiBuffer midi;
    midi.ensureSize (1024);

    test::AllocGuard::reset();
    for (int i = 0; i < 300; ++i)
    {
        // parameter and type changes from the "message thread" between blocks
        if (i % 40 == 10) { s.setEffectParam (rev, 0, (float) ((i / 40) % fx::r3::kNumReverbTypes)); s.setEffectParam (del, 0, 50.0f + (float) i); }
        if (i % 30 == 5) { auto p = eq.getBand (2); p.shape = (i % 60 == 5) ? Shape::Notch : Shape::Bell; p.freqHz = 300.0 + i * 10.0; eq.setBand (2, p); }
        if (i == 150) eq.on.store (false);
        if (i == 200) eq.on.store (true);
        midi.clear();
        if (i % 10 == 0) midi.addEvent (juce::MidiMessage::controllerEvent (1, 91, i % 128), 0);
        test::ScopedAudioThread audio;
        s.process (outs, block, midi);
    }
    CHECK (test::AllocGuard::audioThreadAllocations() == 0);
    CHECK (test::AllocGuard::audioThreadFrees() == 0);
}

TEST_CASE ("New effects are listed, sectioned and keep the old LSCP indices", "[fx][F-19]")
{
    const auto types = EffectFactory::availableTypes();
    CHECK (types[0] == "Reverb");
    CHECK (types[1] == "Delay");
    CHECK (types.contains (EffectFactory::mainReverb));
    CHECK (types.contains (EffectFactory::mainDelay));
    CHECK (EffectFactory::categoryFor (EffectFactory::mainReverb) == "Reverb");
    CHECK (EffectFactory::categoryFor (EffectFactory::mainDelay) == "Delay");
    for (auto& t : types) CHECK (EffectFactory::create (t, 0) != nullptr);

    auto fx = EffectFactory::create (EffectFactory::mainReverb, 0);
    auto* type = fx->findParam ("Type");
    REQUIRE (type != nullptr);
    CHECK (type->isChoice());
    type->set (3.4f);
    CHECK (type->getIndex() == 3);   // selectors snap to whole steps
}
