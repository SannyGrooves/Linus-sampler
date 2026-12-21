#pragma once

#include "library/Categories.h"

#include <juce_events/juce_events.h>
#include <juce_core/juce_core.h>

#include <functional>
#include <map>
#include <mutex>
#include <vector>

namespace linus
{

/** One instrument in the library (fields mirror LSCP GET DB_INSTRUMENT INFO, F-21, plus a category). */
struct LibraryInstrument
{
    int id = -1;
    juce::String directory = "/";
    juce::String name;
    juce::File file;
    int index = 0;
    juce::String formatFamily, formatVersion;
    juce::int64 size = 0;
    juce::Time created, modified;
    juce::String description;
    bool isDrum = false;
    juce::String product, artists, keywords;   // keywords separated by "; "
    int bank = -1, program = -1;                // SoundFont preset, -1 for other formats
    Category category = Category::other;
    bool categoryManual = false;                // set by hand: automatic categorising leaves it alone
    juce::String categoryReason;                // why this category was chosen
};

struct LibraryDirectory
{
    juce::String path;   // "/", "/Strings", "/Strings/Solo"
    juce::String description;
    juce::Time created, modified;
};

/** Search criteria (F-21 FIND DB_INSTRUMENTS). String fields: a regular expression, or words separated by
    spaces (any word matches) or '+' (all words must match). Empty fields are ignored. */
struct LibraryQuery
{
    juce::String name, description, product, artists, keywords;
    juce::int64 sizeMin = -1, sizeMax = -1;
    int isDrum = -1;                  // -1 any, 0 no, 1 yes
    juce::StringArray formatFamilies; // e.g. { "SFZ", "SF2" }
    bool recursive = true;
    int category = -1;                // -1 any, else a Category
};

enum class ScanMode { recursive, nonRecursive, flat };

struct ScanJobInfo
{
    int id = -1;
    int filesTotal = 0, filesScanned = 0;
    juce::String scanning;
    int status = 0;                   // 0..100
    bool finished = false;
    int added = 0, failed = 0;
    // Bulk imports
    bool bulk = false, collecting = false;   // collecting: still looking for files
    int skipped = 0;                  // instruments already in the library
    bool cancelRequested = false, cancelled = false;
    CategoryCounts categories {};     // instruments added per category
};

/** Bulk import: many folders and files at once, each instrument sorted into a category. */
struct BulkImportOptions
{
    enum class Layout
    {
        byCategory,      // <baseDir>/<category>/
        keepFolders,     // <baseDir>/<source folder>/<sub folders>/
        singleFolder     // <baseDir>/
    };
    juce::String baseDir = "/";
    Layout layout = Layout::byCategory;
    bool recursive = true;            // look in sub folders of the folders given
    bool skipExisting = true;         // skip instruments that are anywhere in the library already
    bool sfz = true, sf2 = true;      // formats to import
};

/** Instrument library ("instruments database", F-21): a virtual folder tree of instruments that doesn't move
    files. Stored as JSON (D-014). Thread-safe; scans run on a background thread. */
class InstrumentLibrary : public juce::ChangeBroadcaster
{
public:
    explicit InstrumentLibrary (juce::File storageFile);
    ~InstrumentLibrary() override;

    // Directories
    bool addDirectory (const juce::String& path);
    bool removeDirectory (const juce::String& path, bool force);
    bool renameDirectory (const juce::String& path, const juce::String& newName);
    bool moveDirectory (const juce::String& path, const juce::String& destParent);
    bool copyDirectory (const juce::String& path, const juce::String& destParent);
    bool setDirectoryDescription (const juce::String& path, const juce::String& description);
    bool directoryExists (const juce::String& path) const;
    juce::StringArray listDirectories (const juce::String& path, bool recursive) const;
    LibraryDirectory directoryInfo (const juce::String& path) const;

    // Instruments
    std::vector<LibraryInstrument> listInstruments (const juce::String& path, bool recursive) const;
    bool getInstrument (int id, LibraryInstrument& out) const;
    bool removeInstrument (int id);
    bool renameInstrument (int id, const juce::String& name);
    bool moveInstrument (int id, const juce::String& dir);
    int copyInstrument (int id, const juce::String& dir);
    bool setInstrumentDescription (int id, const juce::String& description);
    bool setInstrumentDrum (int id, bool isDrum);
    bool setInstrumentKeywords (int id, const juce::String& keywords);

    // Categories
    /** Sets the category by hand; automatic categorising won't change it again. */
    bool setInstrumentCategory (int id, Category category);
    /** Goes back to the automatic category. */
    bool resetInstrumentCategory (int id);
    /** Runs the automatic categorising again on every instrument (hand-set ones too if includeManual). Returns how many changed. */
    int reclassifyAll (bool includeManual = false);
    /** Instruments per category inside `dir` (recursive). */
    CategoryCounts categoryCounts (const juce::String& dir = "/") const;

    /** Adds instruments from a file or a folder. Returns a job id (async) or the number added (sync). (F-21) */
    int addInstruments (const juce::String& dbDir, const juce::File& source, ScanMode mode, bool fileAsDir,
                        int instrumentIndex = -1, bool async = true);
    /** Adds every .sfz/.sf2 found in `sources` (folders and files) and sorts each instrument into a category.
        Returns a job id (async), or the number added (sync; `infoOut` receives the summary if given). */
    int bulkImport (const juce::Array<juce::File>& sources, const BulkImportOptions& options, bool async = true,
                    ScanJobInfo* infoOut = nullptr);
    /** Asks a running job to stop after the current file. What was added so far stays. */
    bool cancelJob (int jobId);
    /** The most recent bulk import job (running or finished), or -1. */
    int lastBulkJob() const;
    ScanJobInfo jobInfo (int jobId) const;
    bool waitForJob (int jobId, int timeoutMs);

    std::vector<LibraryInstrument> find (const juce::String& dir, const LibraryQuery& query) const;
    std::vector<LibraryInstrument> findLostFiles() const;
    int relinkFile (const juce::File& oldFile, const juce::File& newFile);
    void format();   // wipe and recreate (F-21 FORMAT INSTRUMENTS_DB)

    int instrumentCount() const;
    bool save() const;
    bool load();
    juce::File getStorageFile() const { return storage; }

    static juce::String normalise (const juce::String& path);
    static bool textMatches (const juce::String& value, const juce::String& pattern);

private:
    struct ScanJob;
    struct BulkJob;
    int addInstrumentsLocked (const juce::String& dbDir, const juce::File& source, ScanMode mode, bool fileAsDir, int index, ScanJobInfo* info);
    int bulkImportRun (const juce::Array<juce::File>& sources, const BulkImportOptions& options, ScanJobInfo* info,
                       std::function<bool()> shouldStop);
    void ensureDirectoryLocked (const juce::String& path);
    juce::String uniqueNameLocked (const juce::String& dir, const juce::String& name) const;
    /** Sets the automatic category of `in` (unless it was set by hand). Touches only `in`. */
    static void classify (LibraryInstrument& in, int presetsInFile);
    std::map<juce::String, int> presetsPerFileLocked() const;
    void changed();

    juce::File storage;
    mutable std::recursive_mutex mutex;
    std::map<juce::String, LibraryDirectory> dirs;
    std::map<int, LibraryInstrument> instruments;
    int nextId = 1;

    juce::ThreadPool scanPool { 1 };
    std::map<int, ScanJobInfo> jobs;
    int nextJobId = 1;
    int bulkJobId = -1;
};

/** Favourites ("orchestras", F-22): named lists of often-used instruments, independent of the library. */
class Favourites : public juce::ChangeBroadcaster
{
public:
    struct Item { juce::String name; juce::File file; int index = 0; };
    struct List { juce::String name, description; std::vector<Item> items; };

    explicit Favourites (juce::File storageFile);

    int addList (const juce::String& name, const juce::String& description = {});
    bool removeList (int i);
    bool renameList (int i, const juce::String& name);
    bool addItem (int list, const Item& item);
    bool removeItem (int list, int item);
    bool moveItem (int list, int item, int delta);       // Alt+Up/Down style reordering
    bool moveList (int i, int delta);
    const std::vector<List>& lists() const { return data; }

    bool save() const;
    bool load();

private:
    juce::File storage;
    std::vector<List> data;
};

} // namespace linus
