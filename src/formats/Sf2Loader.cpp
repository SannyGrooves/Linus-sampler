// SoundFont 2 loader, written from the public SoundFont 2.04 specification (RIFF "sfbk").
// Supported generators: see D-009. Each preset is one instrument (F-09); index = position after
// sorting presets by bank, then program.

#include "formats/FormatLoader.h"

#include <cmath>
#include <map>

namespace linus
{
namespace
{
enum Gen
{
    startAddrsOffset = 0, endAddrsOffset = 1, startloopAddrsOffset = 2, endloopAddrsOffset = 3,
    startAddrsCoarseOffset = 4, initialFilterFc = 8, initialFilterQ = 9, endAddrsCoarseOffset = 12,
    pan = 17, delayVolEnv = 33, attackVolEnv = 34, holdVolEnv = 35, decayVolEnv = 36, sustainVolEnv = 37,
    releaseVolEnv = 38, instrumentGen = 41, keyRange = 43, velRange = 44, startloopAddrsCoarseOffset = 45,
    initialAttenuation = 48, endloopAddrsCoarseOffset = 50, coarseTune = 51, fineTune = 52, sampleID = 53,
    sampleModes = 54, scaleTuning = 56, exclusiveClass = 57, overridingRootKey = 58, numGens = 61
};

struct GenSet
{
    std::array<juce::int16, numGens> value {};
    std::array<bool, numGens> set {};
    void put (int op, juce::int16 v) { if (op >= 0 && op < numGens) { value[(size_t) op] = v; set[(size_t) op] = true; } }
    bool has (int op) const { return set[(size_t) op]; }
    int get (int op, int def) const { return has (op) ? value[(size_t) op] : def; }
    int lo (int op) const { return has (op) ? (int) (juce::uint8) (value[(size_t) op] & 0xff) : 0; }
    int hi (int op) const { return has (op) ? (int) (juce::uint8) ((value[(size_t) op] >> 8) & 0xff) : 127; }
};

struct PresetHeader { juce::String name; int preset, bank, bagIndex; };
struct InstHeader { juce::String name; int bagIndex; };
struct SampleHeader { juce::String name; juce::uint32 start, end, startLoop, endLoop, sampleRate; int originalPitch, pitchCorrection, type; };

struct Sf2File
{
    juce::String name, engineers, comment, version;
    std::vector<PresetHeader> presets;
    std::vector<std::pair<int, int>> pbags, ibags;       // (genIndex, modIndex)
    std::vector<std::pair<int, juce::int16>> pgens, igens;
    std::vector<InstHeader> insts;
    std::vector<SampleHeader> samples;
    juce::int64 smplOffset = -1, smplBytes = 0;
};

juce::String fixedString (const char* p, int n)
{
    int len = 0; while (len < n && p[len] != 0) ++len;
    return juce::String::fromUTF8 (p, len).trim();
}

bool parseSf2 (const juce::File& file, Sf2File& out, juce::String& error)
{
    juce::FileInputStream in (file);
    if (! in.openedOk()) { error = "Can't open " + file.getFullPathName(); return false; }

    char id[4];
    if (in.read (id, 4) != 4 || memcmp (id, "RIFF", 4) != 0) { error = "Not a RIFF file"; return false; }
    const auto riffSize = (juce::int64) (juce::uint32) in.readInt();
    if (in.read (id, 4) != 4 || memcmp (id, "sfbk", 4) != 0) { error = "Not a SoundFont 2 file"; return false; }
    const auto riffEnd = juce::jmin (in.getTotalLength(), 8 + riffSize);

    while (in.getPosition() + 8 <= riffEnd)
    {
        if (in.read (id, 4) != 4) break;
        const auto size = (juce::int64) (juce::uint32) in.readInt();
        const auto chunkStart = in.getPosition();
        if (memcmp (id, "LIST", 4) == 0)
        {
            char listType[4];
            in.read (listType, 4);
            const auto listEnd = chunkStart + size;
            while (in.getPosition() + 8 <= listEnd)
            {
                char sub[4];
                in.read (sub, 4);
                const auto subSize = (juce::int64) (juce::uint32) in.readInt();
                const auto subStart = in.getPosition();
                juce::MemoryBlock data;
                auto readAll = [&] { data.setSize ((size_t) subSize); in.read (data.getData(), (int) subSize); };

                if (memcmp (listType, "INFO", 4) == 0)
                {
                    readAll();
                    const auto text = fixedString ((const char*) data.getData(), (int) subSize);
                    if (memcmp (sub, "INAM", 4) == 0) out.name = text;
                    else if (memcmp (sub, "IENG", 4) == 0) out.engineers = text;
                    else if (memcmp (sub, "ICMT", 4) == 0) out.comment = text;
                    else if (memcmp (sub, "ifil", 4) == 0 && subSize >= 4)
                    {
                        auto* d = (const juce::uint8*) data.getData();
                        out.version = juce::String (d[0] | (d[1] << 8)) + "." + juce::String (d[2] | (d[3] << 8));
                    }
                }
                else if (memcmp (listType, "sdta", 4) == 0 && memcmp (sub, "smpl", 4) == 0)
                {
                    out.smplOffset = subStart;
                    out.smplBytes = subSize;
                }
                else if (memcmp (listType, "pdta", 4) == 0)
                {
                    readAll();
                    auto* d = (const juce::uint8*) data.getData();
                    auto u16 = [d] (size_t o) { return (int) (d[o] | (d[o + 1] << 8)); };
                    auto s16 = [d] (size_t o) { return (juce::int16) (d[o] | (d[o + 1] << 8)); };
                    auto u32 = [d] (size_t o) { return (juce::uint32) d[o] | ((juce::uint32) d[o + 1] << 8) | ((juce::uint32) d[o + 2] << 16) | ((juce::uint32) d[o + 3] << 24); };
                    const auto n = (size_t) subSize;
                    if (memcmp (sub, "phdr", 4) == 0)
                        for (size_t o = 0; o + 38 <= n; o += 38)
                            out.presets.push_back ({ fixedString ((const char*) d + o, 20), u16 (o + 20), u16 (o + 22), u16 (o + 24) });
                    else if (memcmp (sub, "pbag", 4) == 0)
                        for (size_t o = 0; o + 4 <= n; o += 4) out.pbags.push_back ({ u16 (o), u16 (o + 2) });
                    else if (memcmp (sub, "pgen", 4) == 0)
                        for (size_t o = 0; o + 4 <= n; o += 4) out.pgens.push_back ({ u16 (o), s16 (o + 2) });
                    else if (memcmp (sub, "inst", 4) == 0)
                        for (size_t o = 0; o + 22 <= n; o += 22) out.insts.push_back ({ fixedString ((const char*) d + o, 20), u16 (o + 20) });
                    else if (memcmp (sub, "ibag", 4) == 0)
                        for (size_t o = 0; o + 4 <= n; o += 4) out.ibags.push_back ({ u16 (o), u16 (o + 2) });
                    else if (memcmp (sub, "igen", 4) == 0)
                        for (size_t o = 0; o + 4 <= n; o += 4) out.igens.push_back ({ u16 (o), s16 (o + 2) });
                    else if (memcmp (sub, "shdr", 4) == 0)
                        for (size_t o = 0; o + 46 <= n; o += 46)
                            out.samples.push_back ({ fixedString ((const char*) d + o, 20), u32 (o + 20), u32 (o + 24), u32 (o + 28), u32 (o + 32),
                                                     u32 (o + 36), (int) d[o + 40], (int) (juce::int8) d[o + 41], u16 (o + 44) });
                }
                in.setPosition (subStart + subSize + (subSize & 1));
            }
        }
        in.setPosition (chunkStart + size + (size & 1));
    }

    if (out.presets.size() < 2 || out.insts.size() < 2 || out.samples.size() < 2 || out.smplOffset < 0)
    {
        error = "SoundFont is missing preset, instrument or sample data";
        return false;
    }
    return true;
}

/** Real presets (the terminal "EOP" record excluded), sorted by bank then program. */
std::vector<int> sortedPresetIndices (const Sf2File& sf)
{
    std::vector<int> idx;
    for (int i = 0; i + 1 < (int) sf.presets.size(); ++i) idx.push_back (i);
    std::stable_sort (idx.begin(), idx.end(), [&] (int a, int b)
    {
        auto& pa = sf.presets[(size_t) a]; auto& pb = sf.presets[(size_t) b];
        return pa.bank != pb.bank ? pa.bank < pb.bank : pa.preset < pb.preset;
    });
    return idx;
}

GenSet zoneGens (const std::vector<std::pair<int, int>>& bags, const std::vector<std::pair<int, juce::int16>>& gens, int bag)
{
    GenSet g;
    if (bag + 1 >= (int) bags.size()) return g;
    for (int k = bags[(size_t) bag].first; k < bags[(size_t) bag + 1].first && k < (int) gens.size(); ++k)
        g.put (gens[(size_t) k].first, gens[(size_t) k].second);
    return g;
}

GenSet merged (const GenSet& global, const GenSet& zone)
{
    GenSet g = global;
    for (int op = 0; op < numGens; ++op) if (zone.has (op)) g.put (op, zone.value[(size_t) op]);
    return g;
}

float timecentsToSeconds (int tc) { return (float) std::pow (2.0, juce::jlimit (-12000, 8000, tc) / 1200.0); }

InstrumentInfo infoFor (const Sf2File& sf, const PresetHeader& p)
{
    InstrumentInfo info;
    info.name = p.name;
    info.formatFamily = "SF2";
    info.formatVersion = sf.version.isNotEmpty() ? sf.version : "2";
    info.product = sf.name;
    info.artists = sf.engineers;
    info.description = juce::String::formatted ("Bank %d, program %d", p.bank, p.preset);
    info.isDrum = p.bank == 128;
    info.bank = p.bank;
    info.program = p.preset;
    return info;
}

class Sf2Loader final : public FormatLoader
{
public:
    juce::String engineName() const override { return "sf2"; }
    juce::String description() const override { return "SoundFont Format Engine"; }
    bool canLoad (const juce::File& f) const override { return f.hasFileExtension ("sf2"); }

    bool listInstruments (const juce::File& file, std::vector<InstrumentInfo>& out, juce::String& error) const override
    {
        Sf2File sf;
        if (! parseSf2 (file, sf, error)) return false;
        for (int i : sortedPresetIndices (sf))
        {
            auto info = infoFor (sf, sf.presets[(size_t) i]);
            // Key bindings: union of preset zone key ranges.
            const auto& p = sf.presets[(size_t) i];
            const int bagEnd = sf.presets[(size_t) i + 1].bagIndex;
            for (int b = p.bagIndex; b < bagEnd; ++b)
            {
                auto g = zoneGens (sf.pbags, sf.pgens, b);
                if (! g.has (instrumentGen)) continue;
                for (int k = g.lo (keyRange); k <= g.hi (keyRange); ++k) info.keyBindings.set ((size_t) k);
            }
            out.push_back (info);
        }
        return true;
    }

    std::shared_ptr<Instrument> load (const juce::File& file, int index, LoadContext& ctx, juce::String& error) const override
    {
        Sf2File sf;
        if (! parseSf2 (file, sf, error)) return nullptr;
        const auto order = sortedPresetIndices (sf);
        if (index < 0 || index >= (int) order.size()) { error = "Instrument index out of range"; return nullptr; }

        const int pi = order[(size_t) index];
        const auto& p = sf.presets[(size_t) pi];
        auto inst = std::make_shared<Instrument>();
        inst->file = file;
        inst->index = index;
        inst->info = infoFor (sf, p);

        juce::FileInputStream in (file);
        if (! in.openedOk()) { error = "Can't open " + file.getFullPathName(); return nullptr; }
        std::map<int, SampleDataPtr> sampleCache;
        auto loadSample = [&] (int sid) -> SampleDataPtr
        {
            if (auto it = sampleCache.find (sid); it != sampleCache.end()) return it->second;
            const auto& sh = sf.samples[(size_t) sid];
            if ((sh.type & 0x8000) != 0) { ctx.warnings.addIfNotAlreadyThere ("ROM samples are not supported"); return nullptr; }
            const auto frames = (juce::int64) sh.end - (juce::int64) sh.start;
            if (frames <= 0 || (juce::int64) sh.end * 2 > sf.smplBytes) return nullptr;
            juce::HeapBlock<juce::int16> raw ((size_t) frames);
            in.setPosition (sf.smplOffset + (juce::int64) sh.start * 2);
            in.read (raw.get(), (int) (frames * 2));
            juce::AudioBuffer<float> buf (1, (int) frames);
            auto* dst = buf.getWritePointer (0);
            for (juce::int64 i = 0; i < frames; ++i)
                dst[i] = (float) (juce::int16) juce::ByteOrder::swapIfBigEndian ((juce::uint16) raw[i]) / 32768.0f;
            auto sd = SamplePool::makeFromBuffer (sh.name, std::move (buf), sh.sampleRate > 0 ? sh.sampleRate : 44100.0,
                                                  (juce::int64) sh.startLoop - sh.start, (juce::int64) sh.endLoop - sh.start - 1);
            sampleCache[sid] = sd;
            return sd;
        };

        const int pBagEnd = sf.presets[(size_t) pi + 1].bagIndex;
        GenSet pGlobal;
        int zoneCount = 0;
        for (int b = p.bagIndex; b < pBagEnd; ++b)
        {
            auto pz = zoneGens (sf.pbags, sf.pgens, b);
            if (! pz.has (instrumentGen)) { if (b == p.bagIndex) pGlobal = pz; continue; }
            const auto pg = merged (pGlobal, pz);
            const int ii = pz.get (instrumentGen, -1);
            if (ii < 0 || ii + 1 >= (int) sf.insts.size()) continue;
            const auto& ih = sf.insts[(size_t) ii];
            const int iBagEnd = sf.insts[(size_t) ii + 1].bagIndex;

            GenSet iGlobal;
            for (int ib = ih.bagIndex; ib < iBagEnd; ++ib)
            {
                if (ctx.cancelled()) { error = "Cancelled"; return nullptr; }
                auto iz = zoneGens (sf.ibags, sf.igens, ib);
                if (! iz.has (sampleID)) { if (ib == ih.bagIndex) iGlobal = iz; continue; }
                const auto g = merged (iGlobal, iz);
                const int sid = g.get (sampleID, -1);
                if (sid < 0 || sid + 1 >= (int) sf.samples.size()) continue;
                const auto& sh = sf.samples[(size_t) sid];

                Region r;
                r.sample = loadSample (sid);
                if (r.sample == nullptr) continue;
                r.loKey = juce::jmax (g.lo (keyRange), pg.lo (keyRange));
                r.hiKey = juce::jmin (g.hi (keyRange), pg.hi (keyRange));
                r.loVel = juce::jmax (1, juce::jmax (g.lo (velRange), pg.lo (velRange)));
                r.hiVel = juce::jmin (g.hi (velRange), pg.hi (velRange));
                if (r.loKey > r.hiKey || r.loVel > r.hiVel) continue;

                const int root = g.get (overridingRootKey, -1);
                r.pitchKeycenter = root >= 0 ? root : (sh.originalPitch <= 127 ? sh.originalPitch : 60);
                r.pitchKeytrack = (float) g.get (scaleTuning, 100);
                r.tuneCents = (float) ((g.get (coarseTune, 0) + pg.get (coarseTune, 0)) * 100
                                       + g.get (fineTune, 0) + pg.get (fineTune, 0) + sh.pitchCorrection);
                r.volumeDb = -(float) juce::jmax (0, g.get (initialAttenuation, 0) + pg.get (initialAttenuation, 0)) / 10.0f;
                if (g.has (pan) || pg.has (pan))
                    r.pan = (float) juce::jlimit (-500, 500, g.get (pan, 0) + pg.get (pan, 0)) * 0.2f;
                else if ((sh.type & 4) != 0) r.pan = -100.0f;   // left sample of a stereo pair
                else if ((sh.type & 2) != 0) r.pan = 100.0f;    // right sample

                r.egDelay   = timecentsToSeconds (g.get (delayVolEnv, -12000) + pg.get (delayVolEnv, 0));
                r.egAttack  = timecentsToSeconds (g.get (attackVolEnv, -12000) + pg.get (attackVolEnv, 0));
                r.egHold    = timecentsToSeconds (g.get (holdVolEnv, -12000) + pg.get (holdVolEnv, 0));
                r.egDecay   = timecentsToSeconds (g.get (decayVolEnv, -12000) + pg.get (decayVolEnv, 0));
                r.egRelease = timecentsToSeconds (g.get (releaseVolEnv, -12000) + pg.get (releaseVolEnv, 0));
                if (r.egDelay < 0.0011f) r.egDelay = 0.0f;
                if (r.egHold < 0.0011f) r.egHold = 0.0f;
                const int sustainCb = juce::jlimit (0, 1440, g.get (sustainVolEnv, 0) + pg.get (sustainVolEnv, 0));
                r.egSustain = (float) std::pow (10.0, -sustainCb / 200.0);

                const juce::int64 start = g.get (startAddrsOffset, 0) + 32768LL * g.get (startAddrsCoarseOffset, 0);
                const juce::int64 endOff = g.get (endAddrsOffset, 0) + 32768LL * g.get (endAddrsCoarseOffset, 0);
                r.offset = juce::jmax ((juce::int64) 0, start);
                r.end = (juce::int64) sh.end - sh.start - 1 + endOff;
                r.loopStart = (juce::int64) sh.startLoop - sh.start + g.get (startloopAddrsOffset, 0) + 32768LL * g.get (startloopAddrsCoarseOffset, 0);
                r.loopEnd = (juce::int64) sh.endLoop - sh.start - 1 + g.get (endloopAddrsOffset, 0) + 32768LL * g.get (endloopAddrsCoarseOffset, 0);
                const int mode = g.get (sampleModes, 0) & 3;
                r.loopMode = mode == 1 ? LoopMode::continuous : mode == 3 ? LoopMode::sustain : LoopMode::none;

                const int fcCents = g.get (initialFilterFc, 13500) + pg.get (initialFilterFc, 0);
                if (fcCents < 13500)
                {
                    r.filterType = FilterType::lowpass;
                    r.cutoffHz = 8.176f * (float) std::pow (2.0, fcCents / 1200.0);
                    r.resonanceDb = (float) juce::jlimit (0, 960, g.get (initialFilterQ, 0) + pg.get (initialFilterQ, 0)) / 10.0f;
                }

                const int excl = g.get (exclusiveClass, 0);
                if (excl > 0) { r.group = 100000 + excl; r.offBy = r.group; }

                inst->regions.push_back (std::move (r));
                ctx.report ((float) ++zoneCount / (float) juce::jmax (1, (iBagEnd - ih.bagIndex) * juce::jmax (1, pBagEnd - p.bagIndex)));
            }
        }

        if (inst->regions.empty()) { error = "Preset '" + p.name + "' has no playable zones"; return nullptr; }
        inst->computeBindings();
        ctx.report (1.0f);
        return inst;
    }
};
} // namespace

std::unique_ptr<FormatLoader> makeSf2Loader() { return std::make_unique<Sf2Loader>(); }

} // namespace linus
