#include "fx/Effects.h"

#include <cmath>

namespace linus
{

EffectParam& EffectInstance::addParam (juce::String n, float mn, float mx, float def, juce::String unit)
{
    params.push_back (std::make_unique<EffectParam> (std::move (n), mn, mx, def, std::move (unit)));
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
} // namespace

juce::StringArray EffectFactory::availableTypes() { return { "Reverb", "Delay", "Chorus", "Compressor", "EQ" }; }

juce::String EffectFactory::descriptionFor (const juce::String& type)
{
    if (type.equalsIgnoreCase ("Reverb"))     return "Stereo room/hall reverb";
    if (type.equalsIgnoreCase ("Delay"))      return "Stereo delay with filtered feedback";
    if (type.equalsIgnoreCase ("Chorus"))     return "Stereo chorus";
    if (type.equalsIgnoreCase ("Compressor")) return "Dynamics compressor with makeup gain";
    if (type.equalsIgnoreCase ("EQ"))         return "Low and high shelving EQ";
    return {};
}

std::unique_ptr<EffectInstance> EffectFactory::create (const juce::String& type, int id)
{
    std::unique_ptr<EffectInstance> fx;
    if (type.equalsIgnoreCase ("Reverb"))          fx = std::make_unique<ReverbFx>();
    else if (type.equalsIgnoreCase ("Delay"))      fx = std::make_unique<DelayFx>();
    else if (type.equalsIgnoreCase ("Chorus"))     fx = std::make_unique<ChorusFx>();
    else if (type.equalsIgnoreCase ("Compressor")) fx = std::make_unique<CompressorFx>();
    else if (type.equalsIgnoreCase ("EQ"))         fx = std::make_unique<EqFx>();
    if (fx) fx->id = id;
    return fx;
}

} // namespace linus
