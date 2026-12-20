#include "content/DemoContent.h"

#include <cmath>

namespace linus
{

// ------------------------------------------------------------------------------------------------
// SF2 writer (RIFF "sfbk", SoundFont 2.04 layout)
// ------------------------------------------------------------------------------------------------

namespace
{
struct Chunk
{
    juce::MemoryOutputStream data;
    void u8 (int v) { data.writeByte ((char) v); }
    void u16 (int v) { data.writeShort ((short) v); }
    void u32 (juce::uint32 v) { data.writeInt ((int) v); }
    void str (const juce::String& s, int n) { auto u = s.toStdString(); for (int i = 0; i < n; ++i) u8 (i < (int) u.size() && i < n - 1 ? (unsigned char) u[(size_t) i] : 0); }
};

void writeChunk (juce::MemoryOutputStream& out, const char* id, const juce::MemoryBlock& body)
{
    out.write (id, 4);
    out.writeInt ((int) body.getSize());
    out.write (body.getData(), body.getSize());
    if (body.getSize() & 1) out.writeByte (0);
}

void writeList (juce::MemoryOutputStream& out, const char* type, const juce::MemoryBlock& body)
{
    juce::MemoryOutputStream l;
    l.write (type, 4);
    l.write (body.getData(), body.getSize());
    writeChunk (out, "LIST", l.getMemoryBlock());
}
} // namespace

bool Sf2Writer::write (const juce::File& file) const
{
    // INFO
    juce::MemoryOutputStream info;
    { Chunk c; c.u16 (2); c.u16 (4); writeChunk (info, "ifil", c.data.getMemoryBlock()); }
    { Chunk c; c.str ("EMU8000", 8); writeChunk (info, "isng", c.data.getMemoryBlock()); }
    { Chunk c; c.str (name, name.length() + 2 + (name.length() % 2)); writeChunk (info, "INAM", c.data.getMemoryBlock()); }
    { Chunk c; c.str ("Linus Sampler", 14); writeChunk (info, "IENG", c.data.getMemoryBlock()); }

    // sdta: samples back to back, each followed by 46 zero frames (spec)
    juce::MemoryOutputStream smpl;
    std::vector<juce::uint32> starts;
    for (auto& s : samples)
    {
        starts.push_back ((juce::uint32) (smpl.getDataSize() / 2));
        for (auto v : s.data) smpl.writeShort (v);
        for (int i = 0; i < 46; ++i) smpl.writeShort (0);
    }
    juce::MemoryOutputStream sdta;
    writeChunk (sdta, "smpl", smpl.getMemoryBlock());

    // pdta
    Chunk phdr, pbag, pmod, pgen, inst, ibag, imod, igen, shdr;
    int pbagIdx = 0, pgenIdx = 0, ibagIdx = 0, igenIdx = 0;
    for (int p = 0; p < (int) presets.size(); ++p)
    {
        auto& pr = presets[(size_t) p];
        phdr.str (pr.name, 20); phdr.u16 (pr.program); phdr.u16 (pr.bank); phdr.u16 (pbagIdx); phdr.u32 (0); phdr.u32 (0); phdr.u32 (0);
        // one preset zone -> instrument p
        pbag.u16 (pgenIdx); pbag.u16 (0); ++pbagIdx;
        pgen.u16 (41); pgen.u16 (p); ++pgenIdx;

        inst.str (pr.name, 20); inst.u16 (ibagIdx);
        for (auto& z : pr.zones)
        {
            ibag.u16 (igenIdx); ibag.u16 (0); ++ibagIdx;
            auto gen = [&] (int op, int v) { igen.u16 (op); igen.u16 (v & 0xffff); ++igenIdx; };
            gen (43, (z.loKey & 0xff) | ((z.hiKey & 0xff) << 8));   // keyRange must be first
            gen (44, (z.loVel & 0xff) | ((z.hiVel & 0xff) << 8));
            if (z.pan != 0) gen (17, z.pan);
            if (z.attenuationCb != 0) gen (48, z.attenuationCb);
            gen (38, z.releaseTimecents);
            if (z.exclusiveClass != 0) gen (57, z.exclusiveClass);
            if (z.overridingRootKey >= 0) gen (58, z.overridingRootKey);
            if (z.loop) gen (54, 1);
            gen (53, z.sample);                                       // sampleID must be last
        }
    }
    // terminal records
    phdr.str ("EOP", 20); phdr.u16 (0); phdr.u16 (0); phdr.u16 (pbagIdx); phdr.u32 (0); phdr.u32 (0); phdr.u32 (0);
    pbag.u16 (pgenIdx); pbag.u16 (0);
    pmod.data.writeRepeatedByte (0, 10);
    pgen.u16 (0); pgen.u16 (0);
    inst.str ("EOI", 20); inst.u16 (ibagIdx);
    ibag.u16 (igenIdx); ibag.u16 (0);
    imod.data.writeRepeatedByte (0, 10);
    igen.u16 (0); igen.u16 (0);
    for (int i = 0; i < (int) samples.size(); ++i)
    {
        auto& s = samples[(size_t) i];
        const auto st = starts[(size_t) i];
        shdr.str (s.name, 20);
        shdr.u32 (st); shdr.u32 (st + (juce::uint32) s.data.size());
        shdr.u32 (st + (juce::uint32) s.loopStart); shdr.u32 (st + (juce::uint32) s.loopEnd);
        shdr.u32 ((juce::uint32) s.sampleRate); shdr.u8 (s.rootKey); shdr.u8 (0); shdr.u16 (0); shdr.u16 (1);
    }
    shdr.str ("EOS", 20); shdr.data.writeRepeatedByte (0, 26);

    juce::MemoryOutputStream pdta;
    writeChunk (pdta, "phdr", phdr.data.getMemoryBlock());
    writeChunk (pdta, "pbag", pbag.data.getMemoryBlock());
    writeChunk (pdta, "pmod", pmod.data.getMemoryBlock());
    writeChunk (pdta, "pgen", pgen.data.getMemoryBlock());
    writeChunk (pdta, "inst", inst.data.getMemoryBlock());
    writeChunk (pdta, "ibag", ibag.data.getMemoryBlock());
    writeChunk (pdta, "imod", imod.data.getMemoryBlock());
    writeChunk (pdta, "igen", igen.data.getMemoryBlock());
    writeChunk (pdta, "shdr", shdr.data.getMemoryBlock());

    juce::MemoryOutputStream body;
    body.write ("sfbk", 4);
    writeList (body, "INFO", info.getMemoryBlock());
    writeList (body, "sdta", sdta.getMemoryBlock());
    writeList (body, "pdta", pdta.getMemoryBlock());

    juce::MemoryOutputStream riff;
    writeChunk (riff, "RIFF", body.getMemoryBlock());
    file.getParentDirectory().createDirectory();
    return file.replaceWithData (riff.getData(), riff.getDataSize());
}

// ------------------------------------------------------------------------------------------------
// Demo instruments
// ------------------------------------------------------------------------------------------------

namespace demo
{
static constexpr int kRate = 44100;
static constexpr double kPi = juce::MathConstants<double>::pi;

juce::File defaultFolder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("LinusSampler").getChildFile ("Demo");
}

juce::File keysFile (const juce::File& f)       { return f.getChildFile ("Linus Demo Keys.sfz"); }
juce::File padFile (const juce::File& f)        { return f.getChildFile ("Linus Demo Pad.sfz"); }
juce::File drumsFile (const juce::File& f)      { return f.getChildFile ("Linus Demo Drums.sfz"); }
juce::File stringsFile (const juce::File& f)    { return f.getChildFile ("Linus Demo Strings (keyswitch).sfz"); }
juce::File soundFontFile (const juce::File& f)  { return f.getChildFile ("Linus Demo Set.sf2"); }

bool writeWav (const juce::File& file, const std::vector<float>& data, int sampleRate, int loopStart, int loopEnd)
{
    file.getParentDirectory().createDirectory();
    file.deleteFile();
    juce::StringPairArray meta;
    if (loopStart >= 0 && loopEnd > loopStart)
    {
        meta.set ("NumSampleLoops", "1");
        meta.set ("Loop0Start", juce::String (loopStart));
        meta.set ("Loop0End", juce::String (loopEnd));
        meta.set ("Loop0Type", "0");
        meta.set ("MidiUnityNote", "60");
    }
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (file.createOutputStream());
    if (os == nullptr) return false;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sampleRate, 1, 16, meta, 0));
    if (w == nullptr) return false;
    os.release();
    const float* chans[] = { data.data() };
    return w->writeFromFloatArrays (chans, 1, (int) data.size());
}

static double midiHz (int note) { return 440.0 * std::pow (2.0, (note - 69) / 12.0); }

/** Electric-piano-like tone: a few partials with a fast attack and per-partial decay. */
static std::vector<float> keysTone (int note, bool soft)
{
    const double f = midiHz (note);
    const int len = (int) (kRate * 1.8);
    std::vector<float> d ((size_t) len);
    const double decay = juce::jmap ((double) note, 36.0, 96.0, 1.4, 0.35);
    const int partials = soft ? 3 : 7;
    for (int i = 0; i < len; ++i)
    {
        const double t = (double) i / kRate;
        double v = 0.0;
        for (int p = 1; p <= partials; ++p)
        {
            if (f * p > kRate * 0.45) break;
            const double amp = (p == 1 ? 1.0 : (soft ? 0.25 : 0.55) / p);
            v += amp * std::sin (2.0 * kPi * f * p * t) * std::exp (-t * (1.0 + p * 0.9) / decay);
        }
        const double attack = juce::jmin (1.0, t / 0.004);
        d[(size_t) i] = (float) (v * attack * (soft ? 0.35 : 0.55));
    }
    return d;
}

/** Pad: three detuned band-limited saws with integer frequencies, so a 1 s loop is seamless. */
static std::vector<float> padTone (int note, int& loopStart, int& loopEnd, double& tuneCents)
{
    const double target = midiHz (note);
    const double f = std::round (target);
    tuneCents = 1200.0 * std::log2 (target / f);
    const int len = kRate * 2;
    std::vector<float> d ((size_t) len);
    const double det[] = { f - 1.0, f, f + 1.0 };
    for (int i = 0; i < len; ++i)
    {
        const double t = (double) i / kRate;
        double v = 0.0;
        for (double fr : det)
            for (int p = 1; fr * p < kRate * 0.4 && p < 40; ++p)
                v += std::sin (2.0 * kPi * fr * p * t) / p;
        d[(size_t) i] = (float) (v * 0.12);
    }
    loopStart = kRate / 2;
    loopEnd = loopStart + kRate - 1;   // exactly one second
    return d;
}

static std::vector<float> drum (const juce::String& type)
{
    juce::Random rnd (42);
    const bool open = type == "openhat";
    const int len = (int) (kRate * (type == "kick" ? 0.6 : type == "snare" ? 0.35 : open ? 0.5 : 0.09));
    std::vector<float> d ((size_t) len);
    double phase = 0.0, lp = 0.0, hp = 0.0, prev = 0.0;
    for (int i = 0; i < len; ++i)
    {
        const double t = (double) i / kRate;
        double v = 0.0;
        if (type == "kick")
        {
            const double f = 45.0 + 110.0 * std::exp (-t * 30.0);
            phase += 2.0 * kPi * f / kRate;
            v = std::sin (phase) * std::exp (-t * 7.0);
        }
        else if (type == "snare")
        {
            const double noise = rnd.nextFloat() * 2.0 - 1.0;
            lp += 0.35 * (noise - lp);
            phase += 2.0 * kPi * 190.0 / kRate;
            v = (0.6 * lp * std::exp (-t * 16.0) + 0.5 * std::sin (phase) * std::exp (-t * 25.0));
        }
        else
        {
            const double noise = rnd.nextFloat() * 2.0 - 1.0;
            hp = 0.85 * (hp + noise - prev);   // high-pass
            prev = noise;
            v = hp * 0.5 * std::exp (-t * (open ? 6.0 : 45.0));
        }
        d[(size_t) i] = (float) (v * 0.8);
    }
    return d;
}

static std::vector<juce::int16> toInt16 (const std::vector<float>& d)
{
    std::vector<juce::int16> out (d.size());
    for (size_t i = 0; i < d.size(); ++i) out[i] = (juce::int16) juce::jlimit (-32767, 32767, (int) std::lround (d[i] * 32767.0f));
    return out;
}

juce::File install (const juce::File& folder, bool overwrite)
{
    if (! overwrite && soundFontFile (folder).existsAsFile() && keysFile (folder).existsAsFile()) return folder;
    auto samples = folder.getChildFile ("samples");
    samples.createDirectory();

    // Keys: a sample every 6 semitones, two velocity layers.
    juce::String keys = "// Linus Demo Keys - generated by Linus Sampler\n<control> default_path=samples/\n"
                        "<global> ampeg_release=0.35 ampeg_attack=0.002\n";
    for (int root = 36; root <= 96; root += 6)
    {
        for (int layer = 0; layer < 2; ++layer)
        {
            // No %s with String::formatted: on Windows it uses wide printf, where %s expects a wide string.
            const auto name = "keys_" + juce::String (root) + (layer == 0 ? "_soft.wav" : "_hard.wav");
            if (overwrite || ! samples.getChildFile (name).existsAsFile())
                writeWav (samples.getChildFile (name), keysTone (root, layer == 0), kRate);
            keys << "<region> sample=" << name << " pitch_keycenter=" << root << " lokey=" << (root == 36 ? 0 : root - 2)
                 << " hikey=" << (root == 96 ? 127 : root + 3) << (layer == 0 ? " lovel=1 hivel=80" : " lovel=81 hivel=127") << "\n";
        }
    }
    keysFile (folder).replaceWithText (keys);

    // Pad: looped samples every octave.
    juce::String pad = "// Linus Demo Pad - generated by Linus Sampler\n<control> default_path=samples/\n"
                       "<global> loop_mode=loop_continuous ampeg_attack=0.4 ampeg_release=1.2 amp_veltrack=40\n";
    for (int root = 36; root <= 84; root += 12)
    {
        int ls = 0, le = 0; double tune = 0.0;
        auto data = padTone (root, ls, le, tune);
        const auto name = juce::String::formatted ("pad_%d.wav", root);
        if (overwrite || ! samples.getChildFile (name).existsAsFile()) writeWav (samples.getChildFile (name), data, kRate, ls, le);
        pad << "<region> sample=" << name << " pitch_keycenter=" << root << " lokey=" << (root == 36 ? 0 : root - 6)
            << " hikey=" << (root == 84 ? 127 : root + 5) << " tune=" << juce::String (tune, 2) << "\n";
    }
    padFile (folder).replaceWithText (pad);

    // Drums: GM-style kit with an exclusive hi-hat group.
    for (auto t : { "kick", "snare", "closedhat", "openhat" })
        if (overwrite || ! samples.getChildFile (juce::String (t) + ".wav").existsAsFile())
            writeWav (samples.getChildFile (juce::String (t) + ".wav"), drum (t), kRate);
    drumsFile (folder).replaceWithText (
        "// Linus Demo Drums - generated by Linus Sampler\n<control> default_path=samples/\n"
        "<global> loop_mode=one_shot ampeg_release=0.05\n"
        "<region> sample=kick.wav key=36\n"
        "<region> sample=snare.wav key=38\n"
        "<region> sample=snare.wav key=40 tune=150\n"
        "<group> group=1 off_by=2\n<region> sample=openhat.wav key=46\n"
        "<group> group=2\n<region> sample=closedhat.wav key=42\n<region> sample=closedhat.wav key=44 volume=-4\n");

    // Strings with keyswitches: C1 = sustained (pad samples), C#1 = pizzicato (keys samples).
    juce::String strings = "// Linus Demo Strings - keyswitch demo, generated by Linus Sampler\n<control> default_path=samples/\n"
                           "<global> sw_lokey=24 sw_hikey=25 sw_default=24\n"
                           "<group> sw_last=24 loop_mode=loop_continuous ampeg_attack=0.15 ampeg_release=0.6\n";
    for (int root = 36; root <= 84; root += 12)
    {
        int ls, le; double tune;
        padTone (root, ls, le, tune);
        strings << "<region> sample=" << juce::String::formatted ("pad_%d.wav", root) << " pitch_keycenter=" << root
                << " lokey=" << (root == 36 ? 26 : root - 6) << " hikey=" << (root == 84 ? 127 : root + 5) << " tune=" << juce::String (tune, 2) << "\n";
    }
    strings << "<group> sw_last=25 ampeg_release=0.15\n";
    for (int root = 36; root <= 96; root += 6)
        strings << "<region> sample=" << juce::String::formatted ("keys_%d_hard.wav", root) << " pitch_keycenter=" << root
                << " lokey=" << (root == 36 ? 26 : root - 2) << " hikey=" << (root == 96 ? 127 : root + 3) << " end=8000\n";
    stringsFile (folder).replaceWithText (strings);

    // SoundFont: organ (looped), bell, and a drum kit in bank 128.
    Sf2Writer sf;
    sf.name = "Linus Demo Set";
    {
        // Organ: additive drawbar tone at C4 with integer-period loop (261 Hz is close enough; tuned by root)
        std::vector<float> organ ((size_t) kRate);
        for (int i = 0; i < kRate; ++i)
        {
            const double t = (double) i / kRate;
            organ[(size_t) i] = (float) (0.3 * (std::sin (2 * kPi * 262 * t) + 0.5 * std::sin (2 * kPi * 524 * t) + 0.3 * std::sin (2 * kPi * 786 * t)));
        }
        sf.samples.push_back ({ "Organ C4", toInt16 (organ), kRate, 60, 0, kRate - 1 });
        auto bell = keysTone (72, false);
        sf.samples.push_back ({ "Bell C5", toInt16 (bell), kRate, 72, 0, 0 });
        sf.samples.push_back ({ "Kick", toInt16 (drum ("kick")), kRate, 36, 0, 0 });
        sf.samples.push_back ({ "Snare", toInt16 (drum ("snare")), kRate, 38, 0, 0 });
        sf.samples.push_back ({ "Closed hat", toInt16 (drum ("closedhat")), kRate, 42, 0, 0 });
        sf.samples.push_back ({ "Open hat", toInt16 (drum ("openhat")), kRate, 46, 0, 0 });
    }
    Sf2Writer::Preset organ { "Demo Organ", 0, 0, {} };
    organ.zones.push_back ({ 0, 0, 127, 0, 127, true, 0, 0, -3000, 0, -1 });
    Sf2Writer::Preset bell { "Demo Bell", 0, 1, {} };
    bell.zones.push_back ({ 1, 0, 127, 0, 127, false, 0, 0, -1200, 0, -1 });
    Sf2Writer::Preset kit { "Demo Kit", 128, 0, {} };
    kit.zones.push_back ({ 2, 36, 36, 0, 127, false, 0, 0, -2400, 0, 36 });
    kit.zones.push_back ({ 3, 38, 38, 0, 127, false, 0, 0, -2400, 0, 38 });
    kit.zones.push_back ({ 4, 42, 42, 0, 127, false, 0, 0, -2400, 1, 42 });
    kit.zones.push_back ({ 5, 46, 46, 0, 127, false, 0, 0, -2400, 1, 46 });
    sf.presets = { organ, bell, kit };
    sf.write (soundFontFile (folder));

    return folder;
}
} // namespace demo

} // namespace linus
