#include "fx/Effects.h"
#include "fx/groove/GrooveDelay.h"
#include "fx/r3/R3Dsp.h"

#include <cmath>
#include <cstring>

namespace linus
{

EffectParam& EffectInstance::addParam (juce::String n, float mn, float mx, float def, juce::String unit, float skew)
{
    params.push_back (std::make_unique<EffectParam> (std::move (n), mn, mx, def, std::move (unit)));
    params.back()->skew = skew;
    return *params.back();
}

EffectParam& EffectInstance::addChoice (juce::String n, const juce::StringArray& choices, int def)
{
    params.push_back (std::make_unique<EffectParam> (std::move (n), 0.0f, (float) juce::jmax (0, choices.size() - 1), (float) def));
    params.back()->choices = choices;
    return *params.back();
}

EffectParam* EffectInstance::findParam (const juce::String& name)
{
    for (auto& p : params) if (p->name.equalsIgnoreCase (name)) return p.get();
    return nullptr;
}

namespace
{
juce::dsp::AudioBlock<float> blockFor (float** chans, float* l, float* r, int n)
{
    chans[0] = l; chans[1] = r;
    return juce::dsp::AudioBlock<float> (chans, 2, (size_t) n);
}

// --------------------------------------------------------------------------------------------
class ReverbFx final : public EffectInstance
{
public:
    ReverbFx() : EffectInstance ("Reverb")
    {
        size = &addParam ("Size", 0.0f, 1.0f, 0.7f);
        damp = &addParam ("Damping", 0.0f, 1.0f, 0.4f);
        width = &addParam ("Width", 0.0f, 1.0f, 1.0f);
        wet = &addParam ("Wet", 0.0f, 1.0f, 1.0f);
        dry = &addParam ("Dry", 0.0f, 1.0f, 0.0f);
    }
    void prepare (double sr, int) override { reverb.setSampleRate (sr); reverb.reset(); }
    void reset() override { reverb.reset(); }
    void process (float* l, float* r, int n) noexcept override
    {
        juce::Reverb::Parameters p;
        p.roomSize = size->get(); p.damping = damp->get(); p.width = width->get();
        p.wetLevel = wet->get(); p.dryLevel = dry->get();
        reverb.setParameters (p);
        reverb.processStereo (l, r, n);
    }
private:
    juce::Reverb reverb;
    EffectParam *size, *damp, *width, *wet, *dry;
};

// --------------------------------------------------------------------------------------------
class DelayFx final : public EffectInstance
{
public:
    DelayFx() : EffectInstance ("Delay")
    {
        time = &addParam ("Time", 10.0f, 2000.0f, 375.0f, "ms");
        feedback = &addParam ("Feedback", 0.0f, 0.95f, 0.35f);
        mix = &addParam ("Mix", 0.0f, 1.0f, 1.0f);
        tone = &addParam ("Tone", 500.0f, 18000.0f, 6000.0f, "Hz");
    }
    void prepare (double sr, int) override
    {
        sampleRate = sr;
        bufLen = (int) (sr * 2.1) + 1;
        buf[0].assign ((size_t) bufLen, 0.0f);
        buf[1].assign ((size_t) bufLen, 0.0f);
        writePos = 0; lp[0] = lp[1] = 0.0f;
    }
    void reset() override { for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f); lp[0] = lp[1] = 0.0f; }
    void process (float* l, float* r, int n) noexcept override
    {
        if (bufLen == 0) return;
        const int d = juce::jlimit (1, bufLen - 1, (int) (time->get() * 0.001 * sampleRate));
        const float fb = feedback->get(), m = mix->get();
        const float a = (float) std::exp (-2.0 * juce::MathConstants<double>::pi * tone->get() / sampleRate);
        float* io[2] = { l, r };
        for (int i = 0; i < n; ++i)
        {
            int rp = writePos - d; if (rp < 0) rp += bufLen;
            for (int c = 0; c < 2; ++c)
            {
                float delayed = buf[(size_t) c][(size_t) rp];
                lp[c] = delayed + a * (lp[c] - delayed);          // one-pole low-pass in the feedback path
                const float in = io[c][i];
                buf[(size_t) c][(size_t) writePos] = in + lp[c] * fb;
                io[c][i] = in * (1.0f - m) + delayed * m;
            }
            if (++writePos >= bufLen) writePos = 0;
        }
    }
private:
    double sampleRate = 44100.0;
    std::vector<float> buf[2];
    int bufLen = 0, writePos = 0;
    float lp[2] {};
    EffectParam *time, *feedback, *mix, *tone;
};

// --------------------------------------------------------------------------------------------
class ChorusFx final : public EffectInstance
{
public:
    ChorusFx() : EffectInstance ("Chorus")
    {
        rate = &addParam ("Rate", 0.05f, 5.0f, 0.6f, "Hz");
        depth = &addParam ("Depth", 0.0f, 1.0f, 0.35f);
        centre = &addParam ("Delay", 1.0f, 30.0f, 8.0f, "ms");
        fb = &addParam ("Feedback", -0.9f, 0.9f, 0.0f);
        mix = &addParam ("Mix", 0.0f, 1.0f, 1.0f);
    }
    void prepare (double sr, int maxBlock) override
    {
        chorus.prepare ({ sr, (juce::uint32) juce::jmax (1, maxBlock), 2 });
        chorus.reset();
    }
    void reset() override { chorus.reset(); }
    void process (float* l, float* r, int n) noexcept override
    {
        chorus.setRate (rate->get()); chorus.setDepth (depth->get());
        chorus.setCentreDelay (centre->get()); chorus.setFeedback (fb->get()); chorus.setMix (mix->get());
        auto block = blockFor (chans, l, r, n);
        chorus.process (juce::dsp::ProcessContextReplacing<float> (block));
    }
private:
    juce::dsp::Chorus<float> chorus;
    float* chans[2] {};
    EffectParam *rate, *depth, *centre, *fb, *mix;
};

// --------------------------------------------------------------------------------------------
class CompressorFx final : public EffectInstance
{
public:
    CompressorFx() : EffectInstance ("Compressor")
    {
        threshold = &addParam ("Threshold", -60.0f, 0.0f, -18.0f, "dB");
        ratio = &addParam ("Ratio", 1.0f, 20.0f, 3.0f);
        attack = &addParam ("Attack", 0.1f, 200.0f, 10.0f, "ms");
        release = &addParam ("Release", 5.0f, 2000.0f, 150.0f, "ms");
        makeup = &addParam ("Makeup", 0.0f, 24.0f, 3.0f, "dB");
    }
    void prepare (double sr, int maxBlock) override
    {
        comp.prepare ({ sr, (juce::uint32) juce::jmax (1, maxBlock), 2 });
        comp.reset();
    }
    void reset() override { comp.reset(); }
    void process (float* l, float* r, int n) noexcept override
    {
        comp.setThreshold (threshold->get()); comp.setRatio (ratio->get());
        comp.setAttack (attack->get()); comp.setRelease (release->get());
        auto block = blockFor (chans, l, r, n);
        comp.process (juce::dsp::ProcessContextReplacing<float> (block));
        block.multiplyBy (juce::Decibels::decibelsToGain (makeup->get()));
    }
private:
    juce::dsp::Compressor<float> comp;
    float* chans[2] {};
    EffectParam *threshold, *ratio, *attack, *release, *makeup;
};

// --------------------------------------------------------------------------------------------
/** Two RBJ shelving filters. Coefficients are computed in place, so nothing allocates. */
class EqFx final : public EffectInstance
{
public:
    EqFx() : EffectInstance ("EQ")
    {
        lowFreq = &addParam ("Low freq", 30.0f, 1000.0f, 150.0f, "Hz");
        lowGain = &addParam ("Low gain", -18.0f, 18.0f, 0.0f, "dB");
        highFreq = &addParam ("High freq", 1000.0f, 16000.0f, 6000.0f, "Hz");
        highGain = &addParam ("High gain", -18.0f, 18.0f, 0.0f, "dB");
    }
    void prepare (double sr, int) override { sampleRate = sr; reset(); }
    void reset() override { for (auto& b : bands) for (auto& s : b.z) s[0] = s[1] = 0.0f; }
    void process (float* l, float* r, int n) noexcept override
    {
        design (bands[0], lowFreq->get(), lowGain->get(), false);
        design (bands[1], highFreq->get(), highGain->get(), true);
        float* io[2] = { l, r };
        for (auto& b : bands)
        {
            if (std::abs (b.gainDb) < 0.01f) continue;
            for (int c = 0; c < 2; ++c)
            {
                auto& z = b.z[c];
                for (int i = 0; i < n; ++i)
                {
                    const float x = io[c][i];
                    const float y = b.b0 * x + z[0];
                    z[0] = b.b1 * x - b.a1 * y + z[1];
                    z[1] = b.b2 * x - b.a2 * y;
                    io[c][i] = y;
                }
            }
        }
    }
private:
    struct Band { float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, gainDb = 0; float z[2][2] {}; };
    void design (Band& b, float f, float gainDb, bool high) const noexcept
    {
        b.gainDb = gainDb;
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w0 = 2.0 * juce::MathConstants<double>::pi * juce::jlimit (10.0, sampleRate * 0.45, (double) f) / sampleRate;
        const double cw = std::cos (w0), sw = std::sin (w0);
        const double alpha = sw / 2.0 * std::sqrt (2.0);   // shelf slope S = 1
        const double sq = 2.0 * std::sqrt (A) * alpha;
        double b0, b1, b2, a0, a1, a2;
        if (! high)
        {
            b0 = A * ((A + 1) - (A - 1) * cw + sq); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - sq);
            a0 = (A + 1) + (A - 1) * cw + sq;       a1 = -2 * ((A - 1) + (A + 1) * cw);     a2 = (A + 1) + (A - 1) * cw - sq;
        }
        else
        {
            b0 = A * ((A + 1) + (A - 1) * cw + sq); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - sq);
            a0 = (A + 1) - (A - 1) * cw + sq;       a1 = 2 * ((A - 1) - (A + 1) * cw);      a2 = (A + 1) - (A - 1) * cw - sq;
        }
        b.b0 = (float) (b0 / a0); b.b1 = (float) (b1 / a0); b.b2 = (float) (b2 / a0);
        b.a1 = (float) (a1 / a0); b.a2 = (float) (a2 / a0);
    }
    double sampleRate = 44100.0;
    Band bands[2];
    EffectParam *lowFreq, *lowGain, *highFreq, *highGain;
};

// --------------------------------------------------------------------------------------------
/** R3 Verb: the main reverb. Hardware-style algorithmic reverb ported from the R3Verb plugin
    (early-reflection patterns + 8-line FDN tank with 3-band decay and modulation, nine voicings). */
class R3VerbFx final : public EffectInstance
{
public:
    R3VerbFx() : EffectInstance (EffectFactory::mainReverb)
    {
        type      = &addChoice ("Type", fx::r3::reverbTypeNames(), 1);
        time      = &addParam ("Time", 0.3f, 20.0f, 2.5f, "s", 0.45f);
        preDelay  = &addParam ("Pre-delay", 0.1f, 200.0f, 20.0f, "ms", 0.5f);
        erRevDly  = &addParam ("ER>Rev", 0.1f, 100.0f, 20.0f, "ms", 0.6f);
        balance   = &addParam ("ER/Rev bal", 0.0f, 100.0f, 50.0f, "%");
        hiRatio   = &addParam ("High ratio", 0.1f, 1.0f, 0.6f, "x");
        loRatio   = &addParam ("Low ratio", 0.1f, 2.4f, 1.2f, "x");
        diffusion = &addParam ("Diffusion", 0.0f, 10.0f, 8.0f);
        density   = &addParam ("Density", 0.0f, 100.0f, 80.0f, "%");
        liveness  = &addParam ("Liveness", 0.0f, 10.0f, 5.0f);
        lowCut    = &addParam ("Low cut", 20.0f, 1000.0f, 20.0f, "Hz", 0.4f);
        highCut   = &addParam ("High cut", 400.0f, 20000.0f, 20000.0f, "Hz", 0.4f);
        modRate   = &addParam ("Mod rate", 0.05f, 10.0f, 0.8f, "Hz", 0.5f);
        modDepth  = &addParam ("Mod depth", 0.0f, 100.0f, 10.0f, "%");
        wet       = &addParam ("Wet", 0.0f, 1.0f, 1.0f);
        dry       = &addParam ("Dry", 0.0f, 1.0f, 0.0f);
    }
    void prepare (double sr, int) override
    {
        sampleRate = sr;
        reverb.prepare (sr);
        configured = false;
        fadeStep = (float) (1.0 / (0.03 * sr));
        fade = 1.0f;
    }
    void reset() override { reverb.reset(); }
    void process (float* l, float* r, int n) noexcept override
    {
        fx::r3::R3Reverb::Settings s;
        s.type = type->getIndex();
        s.rt60 = time->get();
        s.preDelayMs = preDelay->get();
        s.erRevDelayMs = erRevDly->get();
        s.erRevBalance = balance->get() * 0.01f;
        s.hiRatio = hiRatio->get();
        s.loRatio = loRatio->get();
        s.diffusion = diffusion->get();
        s.density = density->get();
        s.liveness = liveness->get();
        s.lowCutHz = lowCut->get();
        s.highCutHz = highCut->get();
        s.modFreq = modRate->get();
        s.modDepth = modDepth->get();
        if (! configured || std::memcmp (&s, &last, sizeof (s)) != 0)
        {
            if (configured && s.type != last.type) { reverb.reset(); fade = 0.0f; }   // new voicing: restart the tank, fade in
            reverb.configure (s);
            last = s;
            configured = true;
        }
        const float w = wet->get(), d = dry->get();
        for (int i = 0; i < n; ++i)
        {
            float wl, wr;
            reverb.process (0.5f * (l[i] + r[i]), wl, wr);
            if (fade < 1.0f) { fade = juce::jmin (1.0f, fade + fadeStep); wl *= fade; wr *= fade; }
            l[i] = d * l[i] + w * wl;
            r[i] = d * r[i] + w * wr;
        }
    }
private:
    fx::r3::R3Reverb reverb;
    fx::r3::R3Reverb::Settings last;
    bool configured = false;
    double sampleRate = 44100.0;
    float fade = 1.0f, fadeStep = 0.001f;
    EffectParam *type, *time, *preDelay, *erRevDly, *balance, *hiRatio, *loRatio, *diffusion, *density, *liveness,
                *lowCut, *highCut, *modRate, *modDepth, *wet, *dry;
};

// --------------------------------------------------------------------------------------------
/** Groove Delay: dynamic stereo delay ported from the Dynamic Groove Delay plugin. Tempo sync, filtered and
    invertible feedback, three modulation generators (delay time, ping-pong pan, ducking / swell). */
class GrooveDelayFx final : public EffectInstance
{
public:
    GrooveDelayFx() : EffectInstance (EffectFactory::mainDelay)
    {
        const juce::StringArray waves { "Off", "Sine", "Random", "Envelope", "Trigger" };
        time      = &addParam ("Time", 1.0f, 5000.0f, 375.0f, "ms", 0.35f);
        sync      = &addChoice ("Sync", { "Off", "1/16", "1/8", "1/8 dot", "1/4", "1/4 dot", "1/2", "1/1" }, 0);
        feedback  = &addParam ("Feedback", 0.0f, 99.0f, 35.0f, "%");
        lowCut    = &addParam ("FB low cut", 20.0f, 2000.0f, 20.0f, "Hz", 0.3f);
        highCut   = &addParam ("FB high cut", 500.0f, 20000.0f, 8000.0f, "Hz", 0.35f);
        invert    = &addChoice ("FB invert", { "Off", "On" }, 0);
        level     = &addParam ("Delay level", 0.0f, 100.0f, 100.0f, "%");
        direct    = &addParam ("Direct", 0.0f, 100.0f, 0.0f, "%");
        dlyMod    = &addChoice ("Delay mod", waves, 0);
        dlySpeed  = &addParam ("Mod speed", 0.05f, 9.9f, 1.0f, "Hz", 0.5f);
        dlyDepth  = &addParam ("Mod depth", 0.0f, 100.0f, 25.0f, "%");
        panMod    = &addChoice ("Pan mod", waves, 0);
        panSpeed  = &addParam ("Pan speed", 0.05f, 9.9f, 0.4f, "Hz", 0.5f);
        panDepth  = &addParam ("Pan depth", 0.0f, 100.0f, 99.0f, "%");
        dyn       = &addChoice ("Dynamics", { "Off", "Duck", "Swell" }, 0);
        dynDepth  = &addParam ("Dyn depth", 0.0f, 100.0f, 70.0f, "%");
        threshold = &addParam ("Threshold", -60.0f, -3.0f, -30.0f, "dB");
    }
    void prepare (double sr, int) override { engine.prepare (sr); }
    void reset() override { engine.reset(); }
    void setTempo (double b) noexcept override { bpm = (b >= 20.0 && b <= 400.0) ? b : 120.0; }
    void process (float* l, float* r, int n) noexcept override
    {
        static constexpr float ratios[7] = { 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 4.0f };
        fx::groove::Settings s;
        const int div = sync->getIndex();
        s.delayTimeMs = div > 0 ? (float) (60000.0 / bpm) * ratios[juce::jlimit (0, 6, div - 1)] : time->get();
        s.fbLevel = feedback->get() * 0.01f;
        s.fbLowCutHz = lowCut->get();
        s.fbHighCutHz = highCut->get();
        s.fbInvert = invert->getIndex() != 0;
        s.wetLevel = level->get() * 0.01f;
        s.directLevel = direct->get() * 0.01f;
        s.delayModRange = 0.8f;
        const float thr = threshold->get();
        auto gen = [thr] (fx::groove::GenSettings& g, int choice, float speed, float depth)
        {
            g.on = choice > 0;
            g.wave = juce::jmax (0, choice - 1);
            g.speedHz = speed;
            g.depth = depth * 0.01f;
            g.thresholdDb = thr;
        };
        gen (s.gen[0], dlyMod->getIndex(), dlySpeed->get(), dlyDepth->get());
        gen (s.gen[1], panMod->getIndex(), panSpeed->get(), panDepth->get());
        const int d = dyn->getIndex();
        gen (s.gen[2], d > 0 ? 3 : 0, 3.0f, dynDepth->get());   // envelope follower, ~170 ms response
        s.dynReverse = d == 2;
        engine.process (l, r, n, s);
    }
private:
    fx::groove::DelayEngine engine;
    double bpm = 120.0;
    EffectParam *time, *sync, *feedback, *lowCut, *highCut, *invert, *level, *direct, *dlyMod, *dlySpeed, *dlyDepth,
                *panMod, *panSpeed, *panDepth, *dyn, *dynDepth, *threshold;
};
} // namespace

juce::StringArray EffectFactory::availableTypes()
{
    // New types are appended: LSCP scripts address effects by index (CREATE EFFECT_INSTANCE <n>).
    return { "Reverb", "Delay", "Chorus", "Compressor", "EQ", mainReverb, mainDelay };
}

juce::String EffectFactory::descriptionFor (const juce::String& type)
{
    if (type.equalsIgnoreCase (mainReverb))   return "Hardware-style hall/plate/spring reverb (R3)";
    if (type.equalsIgnoreCase ("Reverb"))     return "Simple room/hall reverb";
    if (type.equalsIgnoreCase (mainDelay))    return "Dynamic delay: sync, ducking, pan and time modulation";
    if (type.equalsIgnoreCase ("Delay"))      return "Simple delay with filtered feedback";
    if (type.equalsIgnoreCase ("Chorus"))     return "Stereo chorus";
    if (type.equalsIgnoreCase ("Compressor")) return "Dynamics compressor with makeup gain";
    if (type.equalsIgnoreCase ("EQ"))         return "Low and high shelving EQ";
    return {};
}

juce::String EffectFactory::categoryFor (const juce::String& type)
{
    if (type.equalsIgnoreCase (mainReverb) || type.equalsIgnoreCase ("Reverb")) return "Reverb";
    if (type.equalsIgnoreCase (mainDelay) || type.equalsIgnoreCase ("Delay"))   return "Delay";
    if (type.equalsIgnoreCase ("Chorus"))     return "Modulation";
    if (type.equalsIgnoreCase ("Compressor")) return "Dynamics";
    return "EQ";
}

std::unique_ptr<EffectInstance> EffectFactory::create (const juce::String& type, int id)
{
    std::unique_ptr<EffectInstance> fx;
    if (type.equalsIgnoreCase (mainReverb))        fx = std::make_unique<R3VerbFx>();
    else if (type.equalsIgnoreCase (mainDelay))    fx = std::make_unique<GrooveDelayFx>();
    else if (type.equalsIgnoreCase ("Reverb"))     fx = std::make_unique<ReverbFx>();
    else if (type.equalsIgnoreCase ("Delay"))      fx = std::make_unique<DelayFx>();
    else if (type.equalsIgnoreCase ("Chorus"))     fx = std::make_unique<ChorusFx>();
    else if (type.equalsIgnoreCase ("Compressor")) fx = std::make_unique<CompressorFx>();
    else if (type.equalsIgnoreCase ("EQ"))         fx = std::make_unique<EqFx>();
    if (fx) fx->id = id;
    return fx;
}

} // namespace linus
