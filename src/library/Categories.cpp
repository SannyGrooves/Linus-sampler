#include "library/Categories.h"

#include <vector>

namespace linus
{

namespace
{
const char* const kNames[kNumCategories] =
{
    "Piano", "Mallets & Bells", "Keys & Organ", "Guitar & Plucked", "Bass", "Strings", "Choir & Voice", "Brass", "Woodwinds",
    "Synth Lead", "Synth Pad", "Synth FX", "World", "Percussion", "Drums & Kits", "Sound Effects", "Other"
};

/** Keyword rules, checked in order; the first keyword found wins. Keywords are matched against categoryWords():
      "word"   at the start of a word ("violin" matches "violins")
      "=word"  a whole word ("=ep" matches "EP 2" but not "epic")
      "*word"  anywhere ("*bass" matches "synthbass")
    Phrases that contain another family's word ("bass clarinet", "perc organ") come first. */
struct RuleSource { Category category; const char* keywords; };
const RuleSource kRuleSources[] =
{
    { Category::woodwinds,  "english horn|cor anglais|bassoon|contrabassoon|bass clarinet|bass flute|bass sax|contrabass clarinet|contrabass flute|"
                            "mouth organ|harmonica|basset|wind ensemble|wind section|wind quintet" },
    { Category::strings,    "contrabass|double bass|doublebass|string bass|upright bass|bass viol|violone" },
    { Category::drums,      "bass drum|bassdrum|kick drum|drum kit|drumkit|drum set|drumset|drum machine|drum loop|=808 kit|=909 kit" },
    { Category::bass,       "synth bass|synthbass|sub bass|subbass|=808 bass|bass guitar|bassguitar|fretless|slap bass|acid bass|=reese" },
    { Category::keys,       "perc organ|percussive organ|percussion organ" },

    { Category::percussion, "steel drum|steeldrum|steel pan|steelpan|taiko|timpani|timpano|conga|bongo|djembe|tabla|cajon|darbuka|doumbek|=udu|"
                            "shaker|tambourine|tamborine|cowbell|woodblock|wood block|temple block|agogo|guiro|castanet|=claves|maraca|cabasa|"
                            "=gong|=gongs|percussion|=perc|=percs|frame drum|hand drum|=hang|handpan|bodhran|timbale|surdo|cuica|=whip|anvil|"
                            "melodic tom|synth drum|reverse cymbal" },
    { Category::drums,      "*drum|=kit|=kits|kick|snare|hihat|hi hat|=hat|=hats|cymbal|=ride|=crash|=tom|=toms|=clap|=claps|breakbeat|=breaks|"
                            "=909|tr 808|tr 909|brushes|=brush" },
    { Category::soundFx,    "sfx|foley|sound effect|sound fx|soundfx|=noise|=noises|gunshot|gun shot|helicopter|applause|seashore|=bird|=birds|"
                            "telephone|=phone|explosion|footstep|thunder|=wind|=door|=car|=train|=dog|=water|=ocean|scream|=laugh|=crowd|=siren|"
                            "=alarm|ambience" },
    { Category::synthPad,   "=pad|=pads|polysynth|poly synth|=halo" },
    { Category::synthFx,    "synth fx|synthfx|=fx|sci fi|scifi|=riser|=risers|=sweep|=sweeps|=drone|=drones|texture|soundscape|=glitch|"
                            "orchestra hit|orch hit|orchestral hit|atmosphere|=crystal|=goblin|=goblins|=echoes|brightness|soundtrack" },
    { Category::choir,      "choir|choral|chorale|vocal|voice|=vox|=aah|=aahs|=ahh|=ooh|=oohs|=chant|=chants|singer|humming|=scat" },
    { Category::world,      "sitar|koto|shamisen|kalimba|mbira|bagpipe|bag pipe|shanai|shehnai|=oud|bouzouki|balalaika|erhu|guzheng|=pipa|duduk|"
                            "didgeridoo|didjeridu|banjo|santoor|santur|ethnic|=world|gamelan|=saz|baglama|charango|=kora|shakuhachi|=ney|zurna|"
                            "hulusi|=dizi|yangqin|dulcimer|hurdy|=lute|=lutes|qanun|kanun|zither|=tar|setar|kokyu|=biwa" },
    { Category::woodwinds,  "flute|piccolo|clarinet|oboe|saxophone|=sax|=saxes|recorder|pan flute|panflute|pan pipe|panpipe|whistle|ocarina|"
                            "woodwind|wood wind|=winds|=fife|bottle|=shawm" },
    { Category::brass,      "brass|trumpet|trombone|=tuba|=tubas|horn|flugel|cornet|euphonium|sousaphone|mellophone|bugle|=tpt|=tbn|fanfare" },
    { Category::mallets,    "glockenspiel|=glock|vibraphone|=vibes|=vibe|marimba|xylophone|celesta|celeste|music box|musicbox|tubular bell|"
                            "=chime|=chimes|=bell|=bells|handbell|carillon|crotale|mallet" },
    { Category::keys,       "electric piano|e piano|epiano|=ep|=eps|rhodes|wurli|=clav|=clavi|clavinet|clavichord|harpsichord|cembalo|=organ|"
                            "=organs|hammond|=b 3|accordion|accordian|bandoneon|concertina|harmonium|melodica|=dx 7|fm piano" },
    { Category::piano,      "=piano|=pianos|pianoforte|=pno|steinway|bosendorfer|bösendorfer|=grand|honky|=upright" },
    { Category::strings,    "violin|viola|cello|violoncello|fiddle" },
    { Category::bass,       "*bass" },
    { Category::guitar,     "*guitar|=gtr|=gtrs|nylon|stratocaster|=strat|telecaster|les paul|ukulele|=uke|mandolin|dobro|pedal steel|=twang|"
                            "power chord" },
    { Category::strings,    "string|=ensemble|orchestra|pizz|spiccato|tremolo|=harp|=harps" },
    { Category::synthLead,  "=lead|=leads|=ld|synth lead|monosynth|mono synth|supersaw|=saw|sawtooth|=square|=sine|=pluck|=plucks|=arp|=arps|"
                            "arpeggi|chiptune|=8 bit|calliope|=chiff|charang|=fifths|synth" },
    { Category::keys,       "=keys|=keyboard|=keyboards" },
};

struct Keyword { juce::String pattern, label; };
struct Rule { Category category; std::vector<Keyword> keywords; };

std::vector<Rule> buildRules()
{
    std::vector<Rule> rules;
    for (auto& src : kRuleSources)
    {
        Rule r { src.category, {} };
        juce::StringArray words;
        words.addTokens (juce::String::fromUTF8 (src.keywords), "|", "");
        for (auto w : words)
        {
            const auto mode = w[0];
            if (mode == '=' || mode == '*') w = w.substring (1);
            const auto core = categoryWords (w).trim();
            if (core.isEmpty()) continue;
            r.keywords.push_back ({ mode == '=' ? " " + core + " " : mode == '*' ? core : " " + core, w });
        }
        rules.push_back (std::move (r));
    }
    return rules;
}

const std::vector<Rule>& rules()
{
    static const std::vector<Rule> r = buildRules();
    return r;
}

bool matchKeywords (const juce::String& words, Category& category, juce::String& keyword)
{
    for (auto& r : rules())
        for (auto& k : r.keywords)
            if (words.contains (k.pattern)) { category = r.category; keyword = k.label; return true; }
    return false;
}
} // namespace

juce::String categoryName (Category c)
{
    const int i = (int) c;
    return juce::isPositiveAndBelow (i, kNumCategories) ? juce::String::fromUTF8 (kNames[i]) : juce::String ("Other");
}

Category categoryFromName (const juce::String& name, bool* ok)
{
    const auto n = name.trim();
    for (int i = 0; i < kNumCategories; ++i)
        if (n.equalsIgnoreCase (juce::String::fromUTF8 (kNames[i])))
        {
            if (ok != nullptr) *ok = true;
            return (Category) i;
        }
    if (ok != nullptr) *ok = false;
    return Category::other;
}

Category categoryForGmProgram (int program)
{
    const int p = juce::jlimit (0, 127, program);
    if (p <= 3)   return Category::piano;
    if (p <= 7)   return Category::keys;        // electric pianos, harpsichord, clavinet
    if (p <= 15)  return Category::mallets;     // chromatic percussion
    if (p == 22)  return Category::woodwinds;   // harmonica
    if (p <= 23)  return Category::keys;        // organs, accordions
    if (p <= 31)  return Category::guitar;
    if (p <= 39)  return Category::bass;
    if (p == 47)  return Category::percussion;  // timpani
    if (p <= 51)  return Category::strings;     // solo strings, harp, ensembles
    if (p <= 54)  return Category::choir;
    if (p == 55)  return Category::synthFx;     // orchestra hit
    if (p <= 63)  return Category::brass;
    if (p <= 79)  return Category::woodwinds;   // reed and pipe
    if (p <= 87)  return Category::synthLead;
    if (p <= 95)  return Category::synthPad;
    if (p <= 103) return Category::synthFx;
    if (p <= 111) return Category::world;
    if (p <= 119) return Category::percussion;
    return Category::soundFx;
}

juce::String categoryWords (const juce::String& text)
{
    std::vector<juce::juce_wchar> chars;
    for (auto p = text.getCharPointer(); ! p.isEmpty();) chars.push_back (p.getAndAdvance());

    using CF = juce::CharacterFunctions;
    juce::String out (" "), word;
    auto flush = [&] { if (word.isNotEmpty()) { out << word << " "; word.clear(); } };
    const auto n = chars.size();
    for (size_t i = 0; i < n; ++i)
    {
        const auto c = chars[i];
        if (! CF::isLetterOrDigit (c)) { flush(); continue; }
        if (word.isNotEmpty())
        {
            const auto prev = chars[i - 1];
            const bool split = CF::isDigit (c) != CF::isDigit (prev)                                   // "pad2", "808kick"
                || (CF::isUpperCase (c) && CF::isLowerCase (prev))                                     // "SynthPad"
                || (CF::isUpperCase (c) && CF::isUpperCase (prev) && i + 1 < n && CF::isLowerCase (chars[i + 1]));   // "EPiano"
            if (split) flush();
        }
        word += juce::String::charToString (CF::toLowerCase (c));
    }
    flush();
    return out;
}

Classification classifyInstrument (const CategoryInput& in)
{
    Category c;
    juce::String keyword;
    const bool soundFont = in.formatFamily.equalsIgnoreCase ("SF2");

    if (soundFont && in.bank == 128)
        return { Category::drums, "SoundFont drum bank (128)" };

    if (matchKeywords (categoryWords (in.name), c, keyword))
        return { c, "name contains \"" + keyword + "\"" };

    // A preset of a multi-preset bank, or one not on program 0, is most likely laid out like General MIDI.
    if (soundFont && juce::isPositiveAndBelow (in.program, 128) && (in.presetsInFile > 1 || in.program > 0))
        return { categoryForGmProgram (in.program), "General MIDI program " + juce::String (in.program) };

    if (in.fileName.isNotEmpty() && in.fileName != in.name && matchKeywords (categoryWords (in.fileName), c, keyword))
        return { c, "file name contains \"" + keyword + "\"" };

    if (in.isDrum)
        return { Category::drums, "marked as drums" };

    for (auto& folder : in.folders)
        if (matchKeywords (categoryWords (folder), c, keyword))
            return { c, "folder \"" + folder + "\" contains \"" + keyword + "\"" };

    return { Category::other, "no keyword matched" };
}

} // namespace linus
