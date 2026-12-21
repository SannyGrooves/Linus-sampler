// Instrument categories, bulk import and the category fields of the library (F-21 extension).

#include <catch2/catch_test_macros.hpp>

#include "library/InstrumentLibrary.h"
#include "support/Fixtures.h"

#include <set>

using namespace linus;
using namespace linus::test;

namespace
{
juce::File writeSf2 (const juce::File& f, std::initializer_list<std::tuple<const char*, int, int>> presets)
{
    Sf2Writer w;
    w.name = "Test Set";
    Sf2Writer::Sample s;
    s.name = "Tone";
    for (int i = 0; i < 2000; ++i) s.data.push_back ((juce::int16) (8000.0 * std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * i / 44100.0)));
    w.samples.push_back (s);
    for (auto& [name, bank, program] : presets)
    {
        Sf2Writer::Preset p;
        p.name = name;
        p.bank = bank;
        p.program = program;
        p.zones.push_back ({});
        w.presets.push_back (p);
    }
    REQUIRE (w.write (f));
    return f;
}

/** Lib/ with 7 good SFZ (two named Sustain), a broken SFZ, other files, and a 3-preset SoundFont. */
juce::File makeLibrary (Fixtures& fx)
{
    auto root = fx.dir.getChildFile ("Lib");
    for (auto rel : { "Pianos/Grand Piano.sfz", "Pianos/Rhodes.sfz", "Orchestra/Violin/Sustain.sfz", "Orchestra/Cello/Sustain.sfz",
                      "Drums/Kit 1.sfz", "Synths/Warm Pad.sfz", "Misc/Thing.sfz" })
        fx.sfz (juce::String ("Lib/") + rel, "<region> sample=tone.wav\n");
    fx.sfz ("Lib/Misc/Broken.sfz", "// no regions\n");
    fx.sfz ("Lib/Misc/readme.txt", "not an instrument");
    fx.sfz ("Lib/Misc/Old.gig", "not imported");
    writeSf2 (root.getChildFile ("GM Set.sf2"), { { "Grand Piano", 0, 0 }, { "Preset 40", 0, 40 }, { "Standard", 128, 0 } });
    return root;
}

juce::StringArray namesIn (InstrumentLibrary& lib, const juce::String& dir)
{
    juce::StringArray n;
    for (auto& i : lib.listInstruments (dir, false)) n.add (i.name);
    n.sort (true);
    return n;
}

Category categoryOf (const juce::String& name)
{
    CategoryInput in;
    in.name = name;
    return classifyInstrument (in).category;
}
} // namespace

TEST_CASE ("Category names, words and General MIDI families", "[library][categories]")
{
    for (int i = 0; i < kNumCategories; ++i)
    {
        bool ok = false;
        CHECK (categoryFromName (categoryName (categoryAt (i)).toUpperCase(), &ok) == categoryAt (i));
        CHECK (ok);
    }
    bool ok = true;
    CHECK (categoryFromName ("Kazoos", &ok) == Category::other);
    CHECK_FALSE (ok);

    CHECK (categoryWords ("EPiano_2") == " e piano 2 ");
    CHECK (categoryWords ("SynthPad808Kick") == " synth pad 808 kick ");
    CHECK (categoryWords ("") == " ");

    const std::pair<int, Category> gm[] = {
        { 0, Category::piano }, { 4, Category::keys }, { 11, Category::mallets }, { 19, Category::keys }, { 22, Category::woodwinds },
        { 25, Category::guitar }, { 33, Category::bass }, { 40, Category::strings }, { 46, Category::strings }, { 47, Category::percussion },
        { 48, Category::strings }, { 52, Category::choir }, { 55, Category::synthFx }, { 56, Category::brass }, { 65, Category::woodwinds },
        { 73, Category::woodwinds }, { 80, Category::synthLead }, { 88, Category::synthPad }, { 96, Category::synthFx }, { 104, Category::world },
        { 114, Category::percussion }, { 120, Category::soundFx }, { 127, Category::soundFx } };
    for (auto& [program, category] : gm)
    {
        INFO ("program " << program);
        CHECK (categoryForGmProgram (program) == category);
    }
}

TEST_CASE ("Instrument names are sorted into categories", "[library][categories]")
{
    const std::pair<const char*, Category> cases[] = {
        { "Acoustic Grand Piano", Category::piano },   { "Upright Felt", Category::piano },
        { "Electric Piano 1", Category::keys },         { "EPiano Soft", Category::keys },         { "Rhodes Mk1", Category::keys },
        { "Harpsichord", Category::keys },              { "Drawbar Organ", Category::keys },       { "Percussive Organ", Category::keys },
        { "Accordion", Category::keys },
        { "Vibraphone", Category::mallets },            { "Music Box", Category::mallets },        { "Tubular Bells", Category::mallets },
        { "Glockenspiel", Category::mallets },
        { "Nylon Guitar", Category::guitar },           { "Steel String Guitar", Category::guitar },
        { "Fretless Bass", Category::bass },            { "Synth Bass 2", Category::bass },
        { "Contrabass", Category::strings },            { "Violin Ensemble", Category::strings },  { "Pizzicato Strings", Category::strings },
        { "OrchestralHarp", Category::strings },
        { "Choir Aahs", Category::choir },
        { "Trumpet", Category::brass },                 { "French Horn", Category::brass },
        { "English Horn", Category::woodwinds },        { "Bassoon", Category::woodwinds },        { "Alto Sax", Category::woodwinds },
        { "Pan Flute", Category::woodwinds },           { "Clarinet", Category::woodwinds },       { "Harmonica", Category::woodwinds },
        { "Square Lead", Category::synthLead },         { "Sharp Lead", Category::synthLead },
        { "Warm Pad", Category::synthPad },             { "Orchestra Hit", Category::synthFx },
        { "Sitar", Category::world },
        { "Steel Drums", Category::percussion },        { "Taiko Drum", Category::percussion },
        { "Bass Drum", Category::drums },               { "808 Kit", Category::drums },            { "Snare Rimshot", Category::drums },
        { "Seashore", Category::soundFx },              { "Guitar Fret Noise", Category::soundFx },
        { "Something", Category::other } };
    for (auto& [name, expected] : cases)
    {
        INFO (name << " -> " << categoryName (categoryOf (name)));
        CHECK (categoryOf (name) == expected);
    }
}

TEST_CASE ("Classification order: drum bank, name, General MIDI program, file, drum flag, folders", "[library][categories]")
{
    CategoryInput sf2;
    sf2.formatFamily = "SF2";
    sf2.presetsInFile = 10;

    auto in = sf2;
    in.name = "Orchestra";                    // a GS drum kit name
    in.bank = 128;
    CHECK (classifyInstrument (in).category == Category::drums);

    in = sf2;
    in.name = "Preset 41";
    in.bank = 0;
    in.program = 41;
    const auto gm = classifyInstrument (in);
    CHECK (gm.category == Category::strings);
    CHECK (gm.reason.contains ("General MIDI program 41"));

    in = sf2;
    in.name = "Violin";                       // the name wins over the program
    in.bank = 0;
    in.program = 0;
    CHECK (classifyInstrument (in).category == Category::strings);

    in = sf2;                                 // one preset on program 0 says nothing
    in.name = "My Sound";
    in.bank = 0;
    in.program = 0;
    in.presetsInFile = 1;
    CHECK (classifyInstrument (in).category == Category::other);

    CategoryInput sfz;
    sfz.formatFamily = "SFZ";
    sfz.name = "Thing";
    sfz.fileName = "Cello_sus";
    CHECK (classifyInstrument (sfz).category == Category::strings);

    sfz.name = sfz.fileName = "Sustain";
    sfz.folders = { "Violins", "Strings Library", "Brass" };
    const auto folder = classifyInstrument (sfz);
    CHECK (folder.category == Category::strings);
    CHECK (folder.reason.contains ("Violins"));

    sfz.isDrum = true;                        // the drum flag comes before the folders
    CHECK (classifyInstrument (sfz).category == Category::drums);
}

TEST_CASE ("Bulk import sorts instruments into category folders", "[library][bulk]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("bulk");
    const auto root = makeLibrary (fx);
    InstrumentLibrary lib (fx.dir.getChildFile ("library.json"));

    ScanJobInfo info;
    CHECK (lib.bulkImport ({ root }, {}, false, &info) == 10);
    CHECK (info.finished);
    CHECK (info.filesTotal == 9);              // 8 .sfz and the .sf2; .txt and .gig are left out
    CHECK (info.filesScanned == 9);
    CHECK (info.failed == 1);                  // Broken.sfz
    CHECK (info.added == 10);

    CHECK (info.categories[(size_t) Category::piano] == 2);
    CHECK (info.categories[(size_t) Category::keys] == 1);
    CHECK (info.categories[(size_t) Category::strings] == 3);
    CHECK (info.categories[(size_t) Category::drums] == 2);
    CHECK (info.categories[(size_t) Category::synthPad] == 1);
    CHECK (info.categories[(size_t) Category::other] == 1);
    CHECK (lib.categoryCounts() == info.categories);

    // One library folder per category; same-named instruments get their folder (SFZ) or file (SF2) as context
    CHECK (namesIn (lib, "/Strings").joinIntoString (",") == "Preset 40,Sustain,Sustain [Violin]");
    CHECK (namesIn (lib, "/Piano").joinIntoString (",") == "Grand Piano,Grand Piano [Pianos]");
    CHECK (namesIn (lib, "/Drums & Kits").joinIntoString (",") == "Kit 1,Standard");
    CHECK (namesIn (lib, "/Keys & Organ").joinIntoString (",") == "Rhodes");
    CHECK (namesIn (lib, "/Other").joinIntoString (",") == "Thing");
    for (auto& in : lib.listInstruments ("/Strings", false))
    {
        CHECK (in.category == Category::strings);
        CHECK_FALSE (in.categoryManual);
        CHECK (in.categoryReason.isNotEmpty());
    }
    LibraryQuery q;
    q.category = (int) Category::drums;
    CHECK (lib.find ("/", q).size() == 2);

    // SoundFont presets keep their bank and program
    for (auto& in : lib.listInstruments ("/Drums & Kits", false))
        if (in.name == "Standard") { CHECK (in.bank == 128); CHECK (in.program == 0); }

    // Again: everything is already there
    ScanJobInfo again;
    CHECK (lib.bulkImport ({ root }, {}, false, &again) == 0);
    CHECK (again.skipped == 10);
    CHECK (lib.instrumentCount() == 10);
}

TEST_CASE ("Bulk import options", "[library][bulk]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("bulkopt");
    const auto root = makeLibrary (fx);

    SECTION ("keep the folder structure")
    {
        InstrumentLibrary lib (juce::File {});
        BulkImportOptions o;
        o.layout = BulkImportOptions::Layout::keepFolders;
        o.baseDir = "/Imported";
        CHECK (lib.bulkImport ({ root }, o, false) == 10);
        CHECK (namesIn (lib, "/Imported/Lib/Orchestra/Violin").joinIntoString (",") == "Sustain");
        CHECK (lib.listInstruments ("/Imported/Lib", false).size() == 3);     // the SoundFont presets
        for (auto& in : lib.listInstruments ("/Imported/Lib/Orchestra", true)) CHECK (in.category == Category::strings);
    }
    SECTION ("one folder")
    {
        InstrumentLibrary lib (juce::File {});
        BulkImportOptions o;
        o.layout = BulkImportOptions::Layout::singleFolder;
        o.baseDir = "/All";
        CHECK (lib.bulkImport ({ root }, o, false) == 10);
        CHECK (lib.listInstruments ("/All", false).size() == 10);
        CHECK (lib.listDirectories ("/All", true).isEmpty());
    }
    SECTION ("formats, sub folders and overlapping sources")
    {
        InstrumentLibrary lib (juce::File {});
        BulkImportOptions o;
        o.sf2 = false;
        CHECK (lib.bulkImport ({ root }, o, false) == 7);
        o.sf2 = true;
        o.sfz = false;
        o.recursive = false;
        CHECK (lib.bulkImport ({ root }, o, false) == 3);                      // only GM Set.sf2 is at the top
        InstrumentLibrary lib2 (juce::File {});
        ScanJobInfo info;
        CHECK (lib2.bulkImport ({ root, root.getChildFile ("Pianos"), root.getChildFile ("Pianos/Rhodes.sfz") }, {}, false, &info) == 10);
        CHECK (info.filesTotal == 9);                                          // each file once
    }
    SECTION ("without skipping, the same instrument can be imported into another folder")
    {
        InstrumentLibrary lib (juce::File {});
        BulkImportOptions o;
        o.layout = BulkImportOptions::Layout::singleFolder;
        o.baseDir = "/One";
        CHECK (lib.bulkImport ({ root }, o, false) == 10);
        o.skipExisting = false;
        o.baseDir = "/Two";
        CHECK (lib.bulkImport ({ root }, o, false) == 10);
        CHECK (lib.bulkImport ({ root }, o, false) == 0);                      // but not twice into the same folder
    }
}

TEST_CASE ("Bulk import in the background: progress, cancel and many files", "[library][bulk]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("bulkbg");
    const auto many = fx.dir.getChildFile ("Many");
    constexpr int numFiles = 300;
    for (int i = 0; i < numFiles; ++i)
        fx.sfz ("Many/Violin " + juce::String (i).paddedLeft ('0', 3) + "/Sustain.sfz", "<region> sample=tone.wav\n");
    InstrumentLibrary lib (fx.dir.getChildFile ("library.json"));

    // Cancelled right away: stops early, keeps what it added
    const int first = lib.bulkImport ({ many }, {}, true);
    CHECK (lib.lastBulkJob() == first);
    CHECK (lib.cancelJob (first));
    REQUIRE (lib.waitForJob (first, 20000));
    const auto stopped = lib.jobInfo (first);
    CHECK (stopped.bulk);
    CHECK (stopped.cancelled);
    CHECK (stopped.added < numFiles);
    CHECK (lib.instrumentCount() == stopped.added);
    CHECK_FALSE (lib.cancelJob (first));                                       // finished jobs can't be cancelled

    // The rest, in the background
    const int second = lib.bulkImport ({ many }, {}, true);
    REQUIRE (lib.waitForJob (second, 60000));
    const auto done = lib.jobInfo (second);
    CHECK_FALSE (done.cancelled);
    CHECK (done.filesScanned == numFiles);
    CHECK (done.added + done.skipped == numFiles);
    CHECK (done.status == 100);
    CHECK (lib.instrumentCount() == numFiles);

    // 300 instruments called Sustain in one category folder, each with a unique name
    const auto strings = lib.listInstruments ("/Strings", false);
    CHECK ((int) strings.size() == numFiles);
    std::set<juce::String> names;
    for (auto& in : strings) names.insert (in.name);
    CHECK ((int) names.size() == numFiles);
    CHECK (names.count ("Sustain") == 1);
    CHECK (names.count ("Sustain [Violin 123]") == 1);
}

TEST_CASE ("Categories set by hand, re-categorising and saving", "[library][categories]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("catsave");
    const auto root = makeLibrary (fx);
    const auto file = fx.dir.getChildFile ("library.json");
    InstrumentLibrary lib (file);
    lib.bulkImport ({ root }, {}, false);

    auto thing = lib.listInstruments ("/Other", false).front();
    CHECK (thing.category == Category::other);
    CHECK (lib.setInstrumentCategory (thing.id, Category::synthLead));
    CHECK (lib.reclassifyAll (false) == 0);                                    // hand-set categories stay
    LibraryInstrument now;
    REQUIRE (lib.getInstrument (thing.id, now));
    CHECK (now.category == Category::synthLead);
    CHECK (now.categoryManual);

    REQUIRE (lib.save());
    {
        InstrumentLibrary again (file);
        REQUIRE (again.getInstrument (thing.id, now));
        CHECK (now.category == Category::synthLead);
        CHECK (now.categoryManual);
        CHECK (again.categoryCounts() == lib.categoryCounts());
        for (auto& in : again.listInstruments ("/Strings", false))
            if (in.name == "Preset 40") { CHECK (in.bank == 0); CHECK (in.program == 40); }
        CHECK (again.resetInstrumentCategory (thing.id));
        REQUIRE (again.getInstrument (thing.id, now));
        CHECK (now.category == Category::other);
        CHECK_FALSE (now.categoryManual);
    }

    CHECK (lib.reclassifyAll (true) == 1);                                     // including hand-set ones
    REQUIRE (lib.getInstrument (thing.id, now));
    CHECK (now.category == Category::other);
}

TEST_CASE ("Libraries saved before categories existed are categorised on load", "[library][categories]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("catold");
    const auto sf2 = fx.dir.getChildFile ("Set.sf2").getFullPathName().replace ("\\", "\\\\");
    const auto sfz = fx.dir.getChildFile ("Violin.sfz").getFullPathName().replace ("\\", "\\\\");
    const auto file = fx.dir.getChildFile ("old.json");
    file.replaceWithText (
        "{ \"version\": 1, \"nextId\": 3, \"directories\": [ { \"path\": \"/\" } ], \"instruments\": [\n"
        "  { \"id\": 1, \"dir\": \"/\", \"name\": \"Preset 40\", \"file\": \"" + sf2 + "\", \"index\": 1, \"format\": \"SF2\", \"description\": \"Bank 0, program 40\" },\n"
        "  { \"id\": 2, \"dir\": \"/\", \"name\": \"Violin\", \"file\": \"" + sfz + "\", \"index\": 0, \"format\": \"SFZ\" } ] }");
    InstrumentLibrary lib (file);
    REQUIRE (lib.instrumentCount() == 2);
    LibraryInstrument in;
    REQUIRE (lib.getInstrument (1, in));
    CHECK (in.bank == 0);
    CHECK (in.program == 40);
    CHECK (in.category == Category::strings);
    REQUIRE (lib.getInstrument (2, in));
    CHECK (in.category == Category::strings);
    CHECK (in.bank == -1);
}
