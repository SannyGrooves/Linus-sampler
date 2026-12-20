// Phase 6: instrument library (F-21) and favourites (F-22).

#include <catch2/catch_test_macros.hpp>

#include "library/InstrumentLibrary.h"
#include "support/Fixtures.h"

using namespace linus;
using namespace linus::test;

namespace
{
/** Folder tree: Strings/{Violin,Cello}.sfz, Keys/Piano.sfz, Drums/Kit.sfz, Set.sf2 (3 presets). */
juce::File makeTree (Fixtures& fx)
{
    auto root = fx.dir.getChildFile ("Sounds");
    auto wavFile = fx.wav ("Sounds/samples/tone.wav", 440.0, 0.2);
    juce::ignoreUnused (wavFile);
    for (auto rel : { "Strings/Violin.sfz", "Strings/Cello.sfz", "Keys/Piano.sfz", "Drums/Kit.sfz" })
        fx.sfz (juce::String ("Sounds/") + rel, "<region> sample=../samples/tone.wav\n");
    auto demoDir = demo::install (fx.dir.getChildFile ("demo"));
    demo::soundFontFile (demoDir).copyFileTo (root.getChildFile ("Set.sf2"));
    return root;
}
} // namespace

TEST_CASE ("Library scan modes", "[library][F-21]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("libscan");
    auto root = makeTree (fx);
    InstrumentLibrary lib (fx.dir.getChildFile ("library.json"));

    SECTION ("RECURSIVE rebuilds the folder tree")
    {
        CHECK (lib.addInstruments ("/Mine", root, ScanMode::recursive, false, -1, false) == 7);
        CHECK (lib.directoryExists ("/Mine/Strings"));
        CHECK (lib.listInstruments ("/Mine/Strings", false).size() == 2);
        CHECK (lib.listInstruments ("/Mine", false).size() == 3);       // the three SF2 presets at the top
        CHECK (lib.listInstruments ("/Mine", true).size() == 7);
        CHECK (lib.addInstruments ("/Mine", root, ScanMode::recursive, false, -1, false) == 0);   // only new ones
    }
    SECTION ("NON_RECURSIVE takes the top folder only")
    {
        CHECK (lib.addInstruments ("/Top", root, ScanMode::nonRecursive, false, -1, false) == 3);
    }
    SECTION ("FLAT puts everything in one folder; FILE_AS_DIR makes a folder per file")
    {
        CHECK (lib.addInstruments ("/Flat", root, ScanMode::flat, false, -1, false) == 7);
        CHECK (lib.listDirectories ("/Flat", true).isEmpty());
        CHECK (lib.addInstruments ("/PerFile", root, ScanMode::flat, true, -1, false) == 7);
        CHECK (lib.directoryExists ("/PerFile/Set"));
        CHECK (lib.listInstruments ("/PerFile/Set", false).size() == 3);
    }
    SECTION ("background job reports progress")
    {
        const int job = lib.addInstruments ("/Bg", root, ScanMode::recursive, false, -1, true);
        REQUIRE (lib.waitForJob (job, 10000));
        auto info = lib.jobInfo (job);
        CHECK (info.finished);
        CHECK (info.filesTotal == 5);
        CHECK (info.filesScanned == 5);
        CHECK (info.status == 100);
        CHECK (info.added == 7);
    }
}

TEST_CASE ("Library search (F-21 FIND DB_INSTRUMENTS semantics)", "[library][F-21]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("libfind");
    auto root = makeTree (fx);
    InstrumentLibrary lib (fx.dir.getChildFile ("library.json"));
    lib.addInstruments ("/", root, ScanMode::recursive, false, -1, false);

    auto names = [&] (const LibraryQuery& q, const juce::String& dir = "/")
    {
        juce::StringArray n; for (auto& i : lib.find (dir, q)) n.add (i.name);
        return n.joinIntoString (",");
    };
    LibraryQuery q;
    q.name = "violin cello";                         // words separated by spaces: any
    CHECK (names (q) == "Cello,Violin");
    q.name = "demo+kit";                             // '+': all words
    CHECK (names (q) == "Demo Kit");
    q.name = "^Demo (Organ|Bell)$";                  // regular expression
    CHECK (names (q) == "Demo Bell,Demo Organ");
    q = {}; q.formatFamilies = { "SF2" };
    CHECK (lib.find ("/", q).size() == 3);
    q = {}; q.isDrum = 1;
    CHECK (names (q) == "Demo Kit,Kit");
    q = {}; q.sizeMin = 1000000;
    CHECK (lib.find ("/", q).empty());
    q = {}; q.recursive = false;
    CHECK (lib.find ("/Strings", q).size() == 2);
    CHECK (lib.find ("/", q).size() == 3);

    LibraryInstrument kit;
    for (auto& i : lib.listInstruments ("/Drums", false)) kit = i;
    lib.setInstrumentKeywords (kit.id, "acoustic; brushes");
    q = {}; q.keywords = "brushes";
    CHECK (names (q) == "Kit");
}

TEST_CASE ("Library folders and instrument operations", "[library][F-21]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("libops");
    auto root = makeTree (fx);
    InstrumentLibrary lib (fx.dir.getChildFile ("library.json"));
    lib.addInstruments ("/A", root.getChildFile ("Strings"), ScanMode::recursive, false, -1, false);

    CHECK (lib.addDirectory ("/B"));
    CHECK_FALSE (lib.addDirectory ("/B"));
    CHECK_FALSE (lib.addDirectory ("/X/Y"));                 // parent must exist
    CHECK_FALSE (lib.removeDirectory ("/A", false));         // not empty
    CHECK (lib.copyDirectory ("/A", "/B"));
    CHECK (lib.listInstruments ("/B/A", false).size() == 2);
    CHECK (lib.renameDirectory ("/B/A", "Strings copy"));
    CHECK (lib.directoryExists ("/B/Strings copy"));
    CHECK (lib.moveDirectory ("/B/Strings copy", "/"));
    CHECK (lib.directoryExists ("/Strings copy"));
    CHECK (lib.setDirectoryDescription ("/A", "Bowed"));
    CHECK (lib.directoryInfo ("/A").description == "Bowed");

    auto items = lib.listInstruments ("/A", false);
    REQUIRE (items.size() == 2);
    CHECK (lib.renameInstrument (items[0].id, "Cello (solo)"));
    CHECK (lib.copyInstrument (items[0].id, "/A") > 0);      // copy in the same folder gets a unique name
    CHECK (lib.listInstruments ("/A", false).size() == 3);
    CHECK (lib.moveInstrument (items[1].id, "/B"));
    CHECK (lib.removeInstrument (items[1].id));
    CHECK (lib.removeDirectory ("/Strings copy", true));

    // Lost files and relinking
    auto cello = root.getChildFile ("Strings/Cello.sfz");
    auto moved = root.getChildFile ("Cello moved.sfz");
    cello.moveFileTo (moved);
    CHECK (lib.findLostFiles().size() == 2);                  // original + its copy
    CHECK (lib.relinkFile (cello, moved) == 2);
    CHECK (lib.findLostFiles().empty());

    // Persisted as JSON
    REQUIRE (lib.save());
    InstrumentLibrary again (fx.dir.getChildFile ("library.json"));
    CHECK (again.instrumentCount() == lib.instrumentCount());
    CHECK (again.directoryInfo ("/A").description == "Bowed");

    lib.format();
    CHECK (lib.instrumentCount() == 0);
    CHECK (lib.listDirectories ("/", true).isEmpty());
}

TEST_CASE ("Favourites", "[library][F-22]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("fav");
    auto file = fx.dir.getChildFile ("favourites.xml");
    {
        Favourites f (file);
        const int l = f.addList ("Film", "Strings and pads");
        f.addList ("Live");
        f.addItem (l, { "Pad", fx.dir.getChildFile ("pad.sfz"), 0 });
        f.addItem (l, { "Keys", fx.dir.getChildFile ("keys.sfz"), 0 });
        f.addItem (l, { "Bell", fx.dir.getChildFile ("set.sf2"), 1 });
        CHECK (f.moveItem (l, 2, -2));                       // Alt+Shift+Up: to the top
        CHECK (f.lists()[0].items[0].name == "Bell");
        CHECK (f.moveList (1, -1));
        CHECK (f.lists()[0].name == "Live");
        REQUIRE (f.save());
    }
    Favourites g (file);
    REQUIRE (g.lists().size() == 2);
    CHECK (g.lists()[1].name == "Film");
    CHECK (g.lists()[1].description == "Strings and pads");
    CHECK (g.lists()[1].items[0].index == 1);
    CHECK (g.removeItem (1, 0));
    CHECK (g.lists()[1].items.size() == 2);
}
