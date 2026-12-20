// SFZ loader, written from the public SFZ format reference (https://sfzformat.com). See D-009 for the
// supported opcode subset. Unsupported opcodes are reported as warnings (F-13, mirrors LSCP WRN).

#include "formats/FormatLoader.h"

#include <map>
#include <set>

namespace linus
{
namespace
{
using Opcodes = std::map<juce::String, juce::String>;

const std::set<juce::String>& supportedOpcodes()
{
    static const std::set<juce::String> s {
        "sample", "key", "lokey", "hikey", "lovel", "hivel", "pitch_keycenter", "pitch_keytrack", "tune", "transpose",
        "volume", "pan", "amp_veltrack", "ampeg_delay", "ampeg_attack", "ampeg_hold", "ampeg_decay", "ampeg_sustain",
        "ampeg_release", "loop_mode", "loopmode", "loop_start", "loopstart", "loop_end", "loopend", "offset", "end",
        "trigger", "seq_length", "seq_position", "lorand", "hirand", "sw_lokey", "sw_hikey", "sw_last", "sw_default",
        "group", "off_by", "polyphony_group", "fil_type", "filtype", "cutoff", "resonance", "default_path",
        "note_offset", "octave_offset", "global_label", "group_label", "master_label", "region_label", "sw_label"
    };
    return s;
}

struct SfzDocument
{
    std::vector<Opcodes> regions;
    Opcodes control;
    juce::StringArray warnings;
};

juce::String stripComments (const juce::String& in)
{
    juce::String out;
    out.preallocateBytes (in.getNumBytesAsUTF8());
    auto p = in.getCharPointer();
    while (! p.isEmpty())
    {
        if (*p == '/' && p[1] == '/') { while (! p.isEmpty() && *p != '\n') ++p; continue; }
        if (*p == '/' && p[1] == '*')
        {
            p += 2;
            while (! p.isEmpty() && ! (*p == '*' && p[1] == '/')) ++p;
            if (! p.isEmpty()) p += 2;
            continue;
        }
        out << juce::String::charToString (*p);
        ++p;
    }
    return out;
}

/** Resolves #include and #define (one level of nesting per include, max depth 8). */
juce::String preprocess (const juce::File& file, const juce::File& rootDir, std::map<juce::String, juce::String>& defines, int depth)
{
    if (depth > 8) return {};
    auto text = stripComments (file.loadFileAsString());
    juce::StringArray lines;
    lines.addLines (text);
    juce::String out;
    for (auto line : lines)
    {
        auto t = line.trim();
        if (t.startsWith ("#define"))
        {
            auto rest = t.substring (7).trim();
            auto name = rest.upToFirstOccurrenceOf (" ", false, false).trim();
            auto value = rest.fromFirstOccurrenceOf (" ", false, false).trim();
            if (name.isNotEmpty()) defines[name] = value;
            continue;
        }
        if (t.startsWith ("#include"))
        {
            auto path = t.fromFirstOccurrenceOf ("\"", false, false).upToLastOccurrenceOf ("\"", false, false).replaceCharacter ('\\', '/');
            auto inc = rootDir.getChildFile (path);
            if (inc.existsAsFile()) out << preprocess (inc, rootDir, defines, depth + 1) << "\n";
            continue;
        }
        // Longest names first so $VAR2 isn't replaced by $VAR.
        std::vector<std::pair<juce::String, juce::String>> sorted (defines.begin(), defines.end());
        std::sort (sorted.begin(), sorted.end(), [] (auto& a, auto& b) { return a.first.length() > b.first.length(); });
        for (auto& [k, v] : sorted) line = line.replace (k, v);
        out << line << "\n";
    }
    return out;
}

bool isKeyChar (juce::juce_wchar c) { return juce::CharacterFunctions::isLetterOrDigit (c) || c == '_' || c == '$'; }

/** Is there an "opcode=" token starting at index i? */
bool opcodeStartsAt (const juce::String& s, int i)
{
    int j = i;
    while (j < s.length() && isKeyChar (s[j])) ++j;
    return j > i && j < s.length() && s[j] == '=';
}

SfzDocument parseSfz (const juce::String& text)
{
    SfzDocument doc;
    Opcodes global, master, group, region;
    enum class Scope { inNone, inControl, inGlobal, inMaster, inGroup, inRegion, inOther } scope = Scope::inNone;
    bool inRegion = false;
    std::set<juce::String> warned;

    auto flushRegion = [&]
    {
        if (! inRegion) return;
        // Scopes are applied in order; a "key" in a more specific scope replaces the inherited
        // lokey/hikey/pitch_keycenter (unless that same scope also sets them).
        Opcodes merged;
        for (const Opcodes* scopeMap : { &global, &master, &group, &region })
        {
            if (scopeMap->count ("key") > 0)
                for (auto* k : { "lokey", "hikey", "pitch_keycenter" }) merged.erase (k);
            for (auto& [k, v] : *scopeMap) merged[k] = v;
        }
        doc.regions.push_back (std::move (merged));
        region.clear();
        inRegion = false;
    };

    const int n = text.length();
    int i = 0;
    while (i < n)
    {
        const auto c = text[i];
        if (juce::CharacterFunctions::isWhitespace (c)) { ++i; continue; }
        if (c == '<')
        {
            const int close = text.indexOfChar (i, '>');
            if (close < 0) break;
            const auto header = text.substring (i + 1, close).trim().toLowerCase();
            i = close + 1;
            flushRegion();
            if (header == "control")      scope = Scope::inControl;
            else if (header == "global")  { scope = Scope::inGlobal; global.clear(); master.clear(); group.clear(); }
            else if (header == "master")  { scope = Scope::inMaster; master.clear(); group.clear(); }
            else if (header == "group")   { scope = Scope::inGroup; group.clear(); }
            else if (header == "region")  { scope = Scope::inRegion; inRegion = true; }
            else
            {
                scope = Scope::inOther;
                if (warned.insert ("<" + header + ">").second) doc.warnings.add ("Unsupported header <" + header + "> ignored");
            }
            continue;
        }
        if (isKeyChar (c))
        {
            int j = i;
            while (j < n && isKeyChar (text[j])) ++j;
            if (j >= n || text[j] != '=') { i = j + 1; continue; }
            const auto key = text.substring (i, j).toLowerCase();
            int v = j + 1;
            int e = v;
            // Values run to end of line or to the next "opcode=" / header (sample paths may contain spaces).
            while (e < n && text[e] != '\n' && text[e] != '\r' && text[e] != '<')
            {
                if (juce::CharacterFunctions::isWhitespace (text[e]) && opcodeStartsAt (text, e + 1)) break;
                ++e;
            }
            const auto value = text.substring (v, e).trim();
            i = e;

            if (supportedOpcodes().count (key) == 0 && ! key.startsWith ("label_cc") && warned.insert (key).second)
                doc.warnings.add ("Unsupported opcode '" + key + "' ignored");

            switch (scope)
            {
                case Scope::inControl: doc.control[key] = value; break;
                case Scope::inGlobal:  global[key] = value; break;
                case Scope::inMaster:  master[key] = value; break;
                case Scope::inGroup:   group[key] = value; break;
                case Scope::inRegion:  region[key] = value; break;
                case Scope::inNone:    global[key] = value; break;
                case Scope::inOther:   break;
            }
            continue;
        }
        ++i;
    }
    flushRegion();
    return doc;
}

float toFloat (const Opcodes& o, const char* key, float def)
{
    auto it = o.find (key);
    return it == o.end() ? def : it->second.getFloatValue();
}

juce::int64 toInt64 (const Opcodes& o, const char* key, juce::int64 def)
{
    auto it = o.find (key);
    return it == o.end() ? def : it->second.getLargeIntValue();
}

bool has (const Opcodes& o, const char* key) { return o.find (key) != o.end(); }
juce::String str (const Opcodes& o, const char* key) { auto it = o.find (key); return it == o.end() ? juce::String() : it->second; }

class SfzLoader final : public FormatLoader
{
public:
    juce::String engineName() const override { return "sfz"; }
    juce::String description() const override { return "SFZ Format Engine"; }
    bool canLoad (const juce::File& f) const override { return f.hasFileExtension ("sfz"); }

    bool listInstruments (const juce::File& file, std::vector<InstrumentInfo>& out, juce::String& error) const override
    {
        if (! file.existsAsFile()) { error = "File not found: " + file.getFullPathName(); return false; }
        std::map<juce::String, juce::String> defines;
        auto doc = parseSfz (preprocess (file, file.getParentDirectory(), defines, 0));
        if (doc.regions.empty()) { error = "No <region> found in " + file.getFileName(); return false; }

        InstrumentInfo info;
        info.name = file.getFileNameWithoutExtension();
        info.formatFamily = "SFZ";
        info.formatVersion = "2";
        const int noteOffset = (int) toInt64 (doc.control, "note_offset", 0) + 12 * (int) toInt64 (doc.control, "octave_offset", 0);
        int swLo = -1, swHi = -1;
        for (auto& r : doc.regions)
        {
            int lo = 0, hi = 127;
            if (has (r, "key")) lo = hi = parseNoteName (str (r, "key"), noteOffset);
            if (has (r, "lokey")) lo = parseNoteName (str (r, "lokey"), noteOffset);
            if (has (r, "hikey")) hi = parseNoteName (str (r, "hikey"), noteOffset);
            for (int k = juce::jmax (0, lo); k <= juce::jmin (127, hi); ++k) info.keyBindings.set ((size_t) k);
            if (has (r, "sw_lokey")) swLo = parseNoteName (str (r, "sw_lokey"), noteOffset);
            if (has (r, "sw_hikey")) swHi = parseNoteName (str (r, "sw_hikey"), noteOffset);
        }
        if (swLo >= 0 && swHi >= swLo)
            for (int k = swLo; k <= swHi; ++k) { info.keyswitchBindings.set ((size_t) k); info.keyBindings.reset ((size_t) k); }
        out.push_back (info);
        return true;
    }

    std::shared_ptr<Instrument> load (const juce::File& file, int index, LoadContext& ctx, juce::String& error) const override
    {
        if (index != 0) { error = "SFZ files contain one instrument (index 0)"; return nullptr; }
        if (! file.existsAsFile()) { error = "File not found: " + file.getFullPathName(); return nullptr; }

        std::map<juce::String, juce::String> defines;
        auto doc = parseSfz (preprocess (file, file.getParentDirectory(), defines, 0));
        if (doc.regions.empty()) { error = "No <region> found in " + file.getFileName(); return nullptr; }
        ctx.warnings.addArray (doc.warnings);

        auto inst = std::make_shared<Instrument>();
        inst->file = file;
        inst->index = 0;
        inst->info.name = file.getFileNameWithoutExtension();
        inst->info.formatFamily = "SFZ";
        inst->info.formatVersion = "2";

        const auto baseDir = file.getParentDirectory();
        const auto defaultPath = str (doc.control, "default_path").replaceCharacter ('\\', '/');
        const int noteOffset = (int) toInt64 (doc.control, "note_offset", 0) + 12 * (int) toInt64 (doc.control, "octave_offset", 0);

        std::map<juce::String, SampleDataPtr> loaded;
        int done = 0;
        const int total = (int) doc.regions.size();

        for (auto& o : doc.regions)
        {
            if (ctx.cancelled()) { error = "Cancelled"; return nullptr; }
            ctx.report ((float) done++ / (float) juce::jmax (1, total));

            auto samplePath = str (o, "sample").replaceCharacter ('\\', '/');
            if (samplePath.isEmpty()) continue;
            if (samplePath.startsWithChar ('*')) { ctx.warnings.addIfNotAlreadyThere ("Generated sample '" + samplePath + "' not supported"); continue; }

            Region r;
            const auto loopModeText = (has (o, "loop_mode") ? str (o, "loop_mode") : str (o, "loopmode")).toLowerCase();
            if (loopModeText == "one_shot")             r.loopMode = LoopMode::oneShot;
            else if (loopModeText == "loop_continuous") r.loopMode = LoopMode::continuous;
            else if (loopModeText == "loop_sustain")    r.loopMode = LoopMode::sustain;
            else                                        r.loopMode = LoopMode::none;
            const bool loopModeGiven = loopModeText.isNotEmpty();

            const auto sampleFile = baseDir.getChildFile (defaultPath + samplePath);
            const bool needsRam = r.loopMode == LoopMode::continuous || r.loopMode == LoopMode::sustain;
            const auto cacheKey = sampleFile.getFullPathName() + (needsRam ? "|ram" : "");
            SampleDataPtr sd;
            if (auto it = loaded.find (cacheKey); it != loaded.end()) sd = it->second;
            else
            {
                auto opts = ctx.sampleOptions;
                opts.forceRam = needsRam;
                juce::String sampleError;
                sd = SamplePool::instance().getOrLoadFile (sampleFile, opts, sampleError);
                if (sd == nullptr) { error = sampleError; return nullptr; }
                // No loop_mode given but the file has loop points -> SFZ default is loop_continuous, which needs RAM.
                if (! loopModeGiven && sd->fileLoopEnd > sd->fileLoopStart && sd->streamed)
                {
                    opts.forceRam = true;
                    sd = SamplePool::instance().getOrLoadFile (sampleFile, opts, sampleError);
                    if (sd == nullptr) { error = sampleError; return nullptr; }
                }
                loaded[cacheKey] = sd;
            }
            if (! loopModeGiven && sd->fileLoopEnd > sd->fileLoopStart) r.loopMode = LoopMode::continuous;
            r.sample = sd;

            if (has (o, "key"))
            {
                const int k = parseNoteName (str (o, "key"), noteOffset);
                r.loKey = r.hiKey = r.pitchKeycenter = k;
            }
            if (has (o, "lokey")) r.loKey = parseNoteName (str (o, "lokey"), noteOffset);
            if (has (o, "hikey")) r.hiKey = parseNoteName (str (o, "hikey"), noteOffset);
            if (has (o, "pitch_keycenter"))
            {
                const auto pk = str (o, "pitch_keycenter");
                r.pitchKeycenter = pk.equalsIgnoreCase ("sample") ? 60 : parseNoteName (pk, noteOffset);
            }
            r.loVel = (int) toInt64 (o, "lovel", 1);
            r.hiVel = (int) toInt64 (o, "hivel", 127);
            r.pitchKeytrack = toFloat (o, "pitch_keytrack", 100.0f);
            r.tuneCents = toFloat (o, "tune", 0.0f) + 100.0f * toFloat (o, "transpose", 0.0f);
            r.volumeDb = toFloat (o, "volume", 0.0f);
            r.pan = toFloat (o, "pan", 0.0f);
            r.ampVeltrack = toFloat (o, "amp_veltrack", 100.0f);
            r.egDelay = toFloat (o, "ampeg_delay", 0.0f);
            r.egAttack = toFloat (o, "ampeg_attack", 0.001f);
            r.egHold = toFloat (o, "ampeg_hold", 0.0f);
            r.egDecay = toFloat (o, "ampeg_decay", 0.0f);
            r.egSustain = toFloat (o, "ampeg_sustain", 100.0f) / 100.0f;
            r.egRelease = toFloat (o, "ampeg_release", 0.001f);
            r.loopStart = has (o, "loop_start") ? toInt64 (o, "loop_start", -1) : toInt64 (o, "loopstart", -1);
            r.loopEnd = has (o, "loop_end") ? toInt64 (o, "loop_end", -1) : toInt64 (o, "loopend", -1);
            r.offset = toInt64 (o, "offset", 0);
            r.end = toInt64 (o, "end", -1);
            r.trigger = str (o, "trigger").equalsIgnoreCase ("release") ? Trigger::release : Trigger::attack;
            r.seqLength = juce::jmax (1, (int) toInt64 (o, "seq_length", 1));
            r.seqPosition = juce::jlimit (1, r.seqLength, (int) toInt64 (o, "seq_position", 1));
            r.loRand = toFloat (o, "lorand", 0.0f);
            r.hiRand = toFloat (o, "hirand", 1.0f);
            if (has (o, "sw_last")) r.swLast = parseNoteName (str (o, "sw_last"), noteOffset);
            if (has (o, "sw_lokey")) inst->swLoKey = parseNoteName (str (o, "sw_lokey"), noteOffset);
            if (has (o, "sw_hikey")) inst->swHiKey = parseNoteName (str (o, "sw_hikey"), noteOffset);
            if (has (o, "sw_default")) inst->swDefault = parseNoteName (str (o, "sw_default"), noteOffset);
            r.group = (int) toInt64 (o, "group", toInt64 (o, "polyphony_group", 0));
            r.offBy = (int) toInt64 (o, "off_by", 0);

            const auto fil = (has (o, "fil_type") ? str (o, "fil_type") : str (o, "filtype")).toLowerCase();
            if (has (o, "cutoff"))
            {
                r.cutoffHz = toFloat (o, "cutoff", 20000.0f);
                r.filterType = fil.startsWith ("hpf") ? FilterType::highpass
                             : fil.startsWith ("bpf") ? FilterType::bandpass : FilterType::lowpass;
                r.resonanceDb = toFloat (o, "resonance", 0.0f);
            }

            if (r.loKey < 0 || r.hiKey < 0) { ctx.warnings.addIfNotAlreadyThere ("Region with invalid key range skipped"); continue; }
            inst->regions.push_back (std::move (r));
        }

        if (inst->regions.empty()) { error = "No playable regions in " + file.getFileName(); return nullptr; }
        inst->computeBindings();
        ctx.report (1.0f);
        return inst;
    }
};
} // namespace

std::unique_ptr<FormatLoader> makeSfzLoader() { return std::make_unique<SfzLoader>(); }

} // namespace linus
