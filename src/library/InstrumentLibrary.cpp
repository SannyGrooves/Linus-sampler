#include "library/InstrumentLibrary.h"
#include "formats/FormatLoader.h"

#include <regex>
#include <set>

namespace linus
{

using Lock = std::lock_guard<std::recursive_mutex>;

namespace
{
/** The name as it was in the file: drops the " [context]" or " (2)" that keeps library names unique. */
juce::String nameForClassifying (const juce::String& name)
{
    auto n = name.trimEnd();
    if (n.endsWithChar (']') && n.containsChar ('['))
        n = n.upToLastOccurrenceOf ("[", false, false).trimEnd();
    else if (n.endsWithChar (')') && n.containsChar ('('))
    {
        const auto inner = n.fromLastOccurrenceOf ("(", false, false).dropLastCharacters (1);
        if (inner.isNotEmpty() && inner.containsOnly ("0123456789")) n = n.upToLastOccurrenceOf ("(", false, false).trimEnd();
    }
    return n;
}

/** Old libraries kept a SoundFont preset's bank and program only in the description ("Bank 0, program 12"). */
void parseBankProgram (const juce::String& d, int& bank, int& program)
{
    if (! d.startsWith ("Bank ") || ! d.contains (", program ")) return;
    bank = d.fromFirstOccurrenceOf ("Bank ", false, false).getIntValue();
    program = d.fromFirstOccurrenceOf (", program ", false, false).getIntValue();
}

juce::String instrumentKey (const juce::File& f, int index) { return f.getFullPathName() + "|" + juce::String (index); }
} // namespace

juce::String InstrumentLibrary::normalise (const juce::String& pathIn)
{
    auto p = pathIn.trim().replaceCharacter ('\\', '/');
    juce::StringArray parts;
    parts.addTokens (p, "/", "");
    parts.removeEmptyStrings();
    return "/" + parts.joinIntoString ("/");
}

static juce::String parentOf (const juce::String& path)
{
    if (path == "/") return "/";
    auto p = path.upToLastOccurrenceOf ("/", false, false);
    return p.isEmpty() ? "/" : p;
}

static juce::String leafOf (const juce::String& path) { return path.fromLastOccurrenceOf ("/", false, false); }

static juce::String join (const juce::String& dir, const juce::String& name)
{
    return InstrumentLibrary::normalise (dir + "/" + name.replaceCharacter ('/', '-'));
}

static bool isInside (const juce::String& path, const juce::String& dir)
{
    return dir == "/" || path == dir || path.startsWith (dir + "/");
}

bool InstrumentLibrary::textMatches (const juce::String& value, const juce::String& pattern)
{
    if (pattern.isEmpty()) return true;
    if (pattern.containsAnyOf ("^$.*?[]()|\\{}"))
    {
        try
        {
            std::regex re (pattern.toStdString(), std::regex::icase | std::regex::ECMAScript);
            return std::regex_search (value.toStdString(), re);
        }
        catch (...) { return value.containsIgnoreCase (pattern); }
    }
    if (pattern.containsChar ('+'))
    {
        juce::StringArray words; words.addTokens (pattern, "+", ""); words.trim(); words.removeEmptyStrings();
        for (auto& w : words) if (! value.containsIgnoreCase (w)) return false;
        return true;
    }
    juce::StringArray words; words.addTokens (pattern, " ", ""); words.removeEmptyStrings();
    for (auto& w : words) if (value.containsIgnoreCase (w)) return true;
    return false;
}

InstrumentLibrary::InstrumentLibrary (juce::File storageFile) : storage (std::move (storageFile))
{
    if (! load())
    {
        auto now = juce::Time::getCurrentTime();
        dirs["/"] = { "/", {}, now, now };
    }
}

InstrumentLibrary::~InstrumentLibrary()
{
    scanPool.removeAllJobs (true, 5000);
}

void InstrumentLibrary::changed() { sendChangeMessage(); }

void InstrumentLibrary::ensureDirectoryLocked (const juce::String& pathIn)
{
    const auto path = normalise (pathIn);
    if (dirs.count (path)) return;
    ensureDirectoryLocked (parentOf (path));
    auto now = juce::Time::getCurrentTime();
    dirs[path] = { path, {}, now, now };
}

bool InstrumentLibrary::addDirectory (const juce::String& pathIn)
{
    {
        Lock l (mutex);
        const auto path = normalise (pathIn);
        if (dirs.count (path) || ! dirs.count (parentOf (path))) return false;
        ensureDirectoryLocked (path);
    }
    changed();
    return true;
}

bool InstrumentLibrary::removeDirectory (const juce::String& pathIn, bool force)
{
    {
        Lock l (mutex);
        const auto path = normalise (pathIn);
        if (path == "/" || ! dirs.count (path)) return false;
        bool empty = true;
        for (auto& [p, d] : dirs) if (p != path && isInside (p, path)) empty = false;
        for (auto& [id, in] : instruments) if (isInside (in.directory, path)) empty = false;
        if (! empty && ! force) return false;
        for (auto it = dirs.begin(); it != dirs.end();) it = isInside (it->first, path) ? dirs.erase (it) : std::next (it);
        for (auto it = instruments.begin(); it != instruments.end();) it = isInside (it->second.directory, path) ? instruments.erase (it) : std::next (it);
    }
    changed();
    return true;
}

bool InstrumentLibrary::moveDirectory (const juce::String& pathIn, const juce::String& destParentIn)
{
    {
        Lock l (mutex);
        const auto path = normalise (pathIn), dest = normalise (destParentIn);
        if (path == "/" || ! dirs.count (path) || ! dirs.count (dest) || isInside (dest, path)) return false;
        const auto newPath = join (dest, leafOf (path));
        if (dirs.count (newPath)) return false;
        std::map<juce::String, LibraryDirectory> moved;
        for (auto it = dirs.begin(); it != dirs.end();)
        {
            if (isInside (it->first, path))
            {
                auto d = it->second;
                d.path = newPath + it->first.substring (path.length());
                moved[d.path] = d;
                it = dirs.erase (it);
            }
            else ++it;
        }
        dirs.insert (moved.begin(), moved.end());
        for (auto& [id, in] : instruments)
            if (isInside (in.directory, path)) in.directory = newPath + in.directory.substring (path.length());
    }
    changed();
    return true;
}

bool InstrumentLibrary::renameDirectory (const juce::String& pathIn, const juce::String& newName)
{
    const auto path = normalise (pathIn);
    if (path == "/" || newName.trim().isEmpty()) return false;
    const auto parent = parentOf (path);
    const auto newPath = join (parent, newName.trim());
    {
        Lock l (mutex);
        if (! dirs.count (path) || dirs.count (newPath)) return false;
        std::map<juce::String, LibraryDirectory> moved;
        for (auto it = dirs.begin(); it != dirs.end();)
        {
            if (isInside (it->first, path))
            {
                auto d = it->second; d.path = newPath + it->first.substring (path.length()); d.modified = juce::Time::getCurrentTime();
                moved[d.path] = d; it = dirs.erase (it);
            }
            else ++it;
        }
        dirs.insert (moved.begin(), moved.end());
        for (auto& [id, in] : instruments)
            if (isInside (in.directory, path)) in.directory = newPath + in.directory.substring (path.length());
    }
    changed();
    return true;
}

bool InstrumentLibrary::copyDirectory (const juce::String& pathIn, const juce::String& destParentIn)
{
    {
        Lock l (mutex);
        const auto path = normalise (pathIn), dest = normalise (destParentIn);
        if (path == "/" || ! dirs.count (path) || ! dirs.count (dest) || isInside (dest, path)) return false;
        const auto newPath = join (dest, leafOf (path));
        if (dirs.count (newPath)) return false;
        std::vector<LibraryDirectory> newDirs;
        for (auto& [p, d] : dirs) if (isInside (p, path)) { auto c = d; c.path = newPath + p.substring (path.length()); newDirs.push_back (c); }
        for (auto& d : newDirs) dirs[d.path] = d;
        std::vector<LibraryInstrument> copies;
        for (auto& [id, in] : instruments) if (isInside (in.directory, path)) { auto c = in; c.directory = newPath + in.directory.substring (path.length()); copies.push_back (c); }
        for (auto& c : copies) { c.id = nextId++; instruments[c.id] = c; }
    }
    changed();
    return true;
}

bool InstrumentLibrary::setDirectoryDescription (const juce::String& path, const juce::String& description)
{
    {
        Lock l (mutex);
        auto it = dirs.find (normalise (path));
        if (it == dirs.end()) return false;
        it->second.description = description;
        it->second.modified = juce::Time::getCurrentTime();
    }
    changed();
    return true;
}

bool InstrumentLibrary::directoryExists (const juce::String& path) const { Lock l (mutex); return dirs.count (normalise (path)) > 0; }

juce::StringArray InstrumentLibrary::listDirectories (const juce::String& pathIn, bool recursive) const
{
    Lock l (mutex);
    const auto path = normalise (pathIn);
    juce::StringArray out;
    for (auto& [p, d] : dirs)
    {
        if (p == path || ! isInside (p, path)) continue;
        if (recursive || parentOf (p) == path) out.add (p);
    }
    return out;
}

LibraryDirectory InstrumentLibrary::directoryInfo (const juce::String& path) const
{
    Lock l (mutex);
    auto it = dirs.find (normalise (path));
    return it == dirs.end() ? LibraryDirectory {} : it->second;
}

std::vector<LibraryInstrument> InstrumentLibrary::listInstruments (const juce::String& pathIn, bool recursive) const
{
    Lock l (mutex);
    const auto path = normalise (pathIn);
    std::vector<LibraryInstrument> out;
    for (auto& [id, in] : instruments)
        if (recursive ? isInside (in.directory, path) : in.directory == path) out.push_back (in);
    std::sort (out.begin(), out.end(), [] (auto& a, auto& b) { return a.name.compareNatural (b.name) < 0; });
    return out;
}

bool InstrumentLibrary::getInstrument (int id, LibraryInstrument& out) const
{
    Lock l (mutex);
    auto it = instruments.find (id);
    if (it == instruments.end()) return false;
    out = it->second;
    return true;
}

bool InstrumentLibrary::removeInstrument (int id)
{
    { Lock l (mutex); if (instruments.erase (id) == 0) return false; }
    changed();
    return true;
}

juce::String InstrumentLibrary::uniqueNameLocked (const juce::String& dir, const juce::String& name) const
{
    auto taken = [&] (const juce::String& n) { for (auto& [id, in] : instruments) if (in.directory == dir && in.name == n) return true; return false; };
    if (! taken (name)) return name;
    for (int i = 2;; ++i) if (! taken (name + " (" + juce::String (i) + ")")) return name + " (" + juce::String (i) + ")";
}

bool InstrumentLibrary::renameInstrument (int id, const juce::String& name)
{
    {
        Lock l (mutex);
        auto it = instruments.find (id);
        if (it == instruments.end() || name.trim().isEmpty()) return false;
        it->second.name = uniqueNameLocked (it->second.directory, name.trim().replaceCharacter ('/', '-'));
        it->second.modified = juce::Time::getCurrentTime();
    }
    changed();
    return true;
}

bool InstrumentLibrary::moveInstrument (int id, const juce::String& dir)
{
    {
        Lock l (mutex);
        auto it = instruments.find (id);
        const auto d = normalise (dir);
        if (it == instruments.end() || ! dirs.count (d)) return false;
        it->second.directory = d;
        it->second.name = uniqueNameLocked (d, it->second.name);
    }
    changed();
    return true;
}

int InstrumentLibrary::copyInstrument (int id, const juce::String& dir)
{
    int newId = -1;
    {
        Lock l (mutex);
        auto it = instruments.find (id);
        const auto d = normalise (dir);
        if (it == instruments.end() || ! dirs.count (d)) return -1;
        auto c = it->second;
        c.id = newId = nextId++;
        c.directory = d;
        c.name = uniqueNameLocked (d, c.name);
        instruments[c.id] = c;
    }
    changed();
    return newId;
}

bool InstrumentLibrary::setInstrumentDescription (int id, const juce::String& description)
{
    { Lock l (mutex); auto it = instruments.find (id); if (it == instruments.end()) return false; it->second.description = description; }
    changed(); return true;
}

bool InstrumentLibrary::setInstrumentDrum (int id, bool isDrum)
{
    { Lock l (mutex); auto it = instruments.find (id); if (it == instruments.end()) return false; it->second.isDrum = isDrum; }
    changed(); return true;
}

bool InstrumentLibrary::setInstrumentKeywords (int id, const juce::String& keywords)
{
    { Lock l (mutex); auto it = instruments.find (id); if (it == instruments.end()) return false; it->second.keywords = keywords; }
    changed(); return true;
}

// ---- categories

void InstrumentLibrary::classify (LibraryInstrument& in, int presetsInFile)
{
    if (in.categoryManual) return;
    CategoryInput ci;
    ci.name = nameForClassifying (in.name);
    ci.fileName = in.file.getFileNameWithoutExtension();
    auto dir = in.file.getParentDirectory();
    for (int i = 0; i < 3 && dir.getParentDirectory() != dir; ++i, dir = dir.getParentDirectory())
        if (dir.getFileName().isNotEmpty()) ci.folders.add (dir.getFileName());
    juce::StringArray libraryFolders;
    libraryFolders.addTokens (in.directory, "/", "");
    libraryFolders.removeEmptyStrings();
    for (int i = libraryFolders.size(); --i >= 0;) ci.folders.addIfNotAlreadyThere (libraryFolders[i]);
    ci.formatFamily = in.formatFamily;
    ci.isDrum = in.isDrum;
    ci.bank = in.bank;
    ci.program = in.program;
    ci.presetsInFile = presetsInFile;
    const auto c = classifyInstrument (ci);
    in.category = c.category;
    in.categoryReason = c.reason;
}

std::map<juce::String, int> InstrumentLibrary::presetsPerFileLocked() const
{
    std::map<juce::String, int> n;
    for (auto& [id, in] : instruments) ++n[in.file.getFullPathName()];
    return n;
}

bool InstrumentLibrary::setInstrumentCategory (int id, Category category)
{
    {
        Lock l (mutex);
        auto it = instruments.find (id);
        if (it == instruments.end() || category == Category::count) return false;
        it->second.category = category;
        it->second.categoryManual = true;
        it->second.categoryReason = "set by hand";
    }
    changed();
    return true;
}

bool InstrumentLibrary::resetInstrumentCategory (int id)
{
    {
        Lock l (mutex);
        auto it = instruments.find (id);
        if (it == instruments.end()) return false;
        it->second.categoryManual = false;
        int presets = 0;
        for (auto& [i, in] : instruments) if (in.file == it->second.file) ++presets;
        classify (it->second, presets);
    }
    changed();
    return true;
}

int InstrumentLibrary::reclassifyAll (bool includeManual)
{
    int n = 0;
    {
        Lock l (mutex);
        auto presets = presetsPerFileLocked();
        for (auto& [id, in] : instruments)
        {
            if (in.categoryManual && ! includeManual) continue;
            const auto before = in.category;
            in.categoryManual = false;
            classify (in, presets[in.file.getFullPathName()]);
            if (in.category != before) ++n;
        }
    }
    changed();
    return n;
}

CategoryCounts InstrumentLibrary::categoryCounts (const juce::String& dirIn) const
{
    Lock l (mutex);
    const auto dir = normalise (dirIn);
    CategoryCounts counts {};
    for (auto& [id, in] : instruments)
        if (isInside (in.directory, dir)) ++counts[(size_t) in.category];
    return counts;
}

int InstrumentLibrary::addInstrumentsLocked (const juce::String& dbDirIn, const juce::File& source, ScanMode mode, bool fileAsDir, int index, ScanJobInfo* info)
{
    const auto dbDir = normalise (dbDirIn);
    std::vector<juce::File> files;
    if (source.existsAsFile()) files.push_back (source);
    else if (source.isDirectory())
    {
        const bool deep = mode != ScanMode::nonRecursive;
        for (auto& f : source.findChildFiles (juce::File::findFiles, deep, "*.sfz;*.sf2;*.gig"))
            files.push_back (f);
        std::sort (files.begin(), files.end(), [] (auto& a, auto& b) { return a.getFullPathName() < b.getFullPathName(); });
    }

    {
        Lock l (mutex);
        ensureDirectoryLocked (dbDir);
        if (info) info->filesTotal = (int) files.size();
    }

    int added = 0, failed = 0, scanned = 0;
    for (auto& f : files)
    {
        if (info) { Lock l (mutex); info->scanning = f.getFullPathName(); }
        std::vector<InstrumentInfo> infos;
        juce::String error;
        const auto* loader = FormatRegistry::instance().loaderFor (f);
        if (loader == nullptr || ! loader->listInstruments (f, infos, error)) ++failed;
        else
        {
            juce::String dir = dbDir;
            if (mode == ScanMode::recursive && source.isDirectory())
            {
                const auto rel = f.getParentDirectory().getRelativePathFrom (source).replaceCharacter ('\\', '/');
                if (rel != ".") dir = normalise (dbDir + "/" + rel);
            }
            if (fileAsDir) dir = join (dir, f.getFileNameWithoutExtension());

            Lock l (mutex);
            ensureDirectoryLocked (dir);
            for (int i = 0; i < (int) infos.size(); ++i)
            {
                if (index >= 0 && i != index) continue;
                bool exists = false;
                for (auto& [id, in] : instruments)
                    if (in.directory == dir && in.file == f && in.index == i) { exists = true; break; }
                if (exists) continue;

                LibraryInstrument in;
                in.id = nextId++;
                in.directory = dir;
                in.name = (infos.size() > 1 || infos[(size_t) i].name.isNotEmpty())
                              ? infos[(size_t) i].name.replaceCharacter ('/', '-') : f.getFileNameWithoutExtension();
                in.file = f;
                in.index = i;
                in.formatFamily = infos[(size_t) i].formatFamily;
                in.formatVersion = infos[(size_t) i].formatVersion;
                in.size = f.getSize();
                in.created = in.modified = juce::Time::getCurrentTime();
                in.description = infos[(size_t) i].description;
                in.isDrum = infos[(size_t) i].isDrum || f.getFileName().containsIgnoreCase ("drum") || f.getFileName().containsIgnoreCase ("kit");
                in.product = infos[(size_t) i].product;
                in.artists = infos[(size_t) i].artists;
                in.bank = infos[(size_t) i].bank;
                in.program = infos[(size_t) i].program;
                classify (in, (int) infos.size());
                in.name = uniqueNameLocked (dir, in.name);
                instruments[in.id] = in;
                ++added;
                if (info) ++info->categories[(size_t) in.category];
            }
        }
        ++scanned;
        if (info)
        {
            Lock l (mutex);
            info->filesScanned = scanned;
            info->status = files.empty() ? 100 : (int) (100.0 * scanned / (double) files.size());
        }
    }
    if (info) { Lock l (mutex); info->added = added; info->failed = failed; info->status = 100; info->finished = true; info->scanning = {}; }
    return added;
}

struct InstrumentLibrary::ScanJob final : public juce::ThreadPoolJob
{
    ScanJob (InstrumentLibrary& o, int id, juce::String d, juce::File s, ScanMode m, bool fad, int idx)
        : ThreadPoolJob ("Library scan"), owner (o), jobId (id), dir (std::move (d)), source (std::move (s)), mode (m), fileAsDir (fad), index (idx) {}
    JobStatus runJob() override
    {
        ScanJobInfo* info = nullptr;
        { Lock l (owner.mutex); info = &owner.jobs[jobId]; }
        owner.addInstrumentsLocked (dir, source, mode, fileAsDir, index, info);
        owner.save();
        owner.changed();
        return jobHasFinished;
    }
    InstrumentLibrary& owner;
    int jobId; juce::String dir; juce::File source; ScanMode mode; bool fileAsDir; int index;
};

int InstrumentLibrary::addInstruments (const juce::String& dbDir, const juce::File& source, ScanMode mode, bool fileAsDir, int index, bool async)
{
    if (! async)
    {
        const int n = addInstrumentsLocked (dbDir, source, mode, fileAsDir, index, nullptr);
        changed();
        return n;
    }
    int id;
    {
        Lock l (mutex);
        id = nextJobId++;
        jobs[id].id = id;
    }
    scanPool.addJob (new ScanJob (*this, id, dbDir, source, mode, fileAsDir, index), true);
    return id;
}

// ---- bulk import

namespace
{
/** A free name in `dir`: the name, then "name [context]", then "name (2)", "name (3)"... */
juce::String uniqueIn (const std::set<juce::String>& names, const juce::String& dir, const juce::String& name, const juce::String& context)
{
    auto taken = [&] (const juce::String& n) { return names.count (dir + "\n" + n) > 0; };
    if (! taken (name)) return name;
    if (context.isNotEmpty() && context != name && ! taken (name + " [" + context + "]")) return name + " [" + context + "]";
    for (int i = 2;; ++i)
        if (! taken (name + " (" + juce::String (i) + ")")) return name + " (" + juce::String (i) + ")";
}
} // namespace

int InstrumentLibrary::bulkImportRun (const juce::Array<juce::File>& sources, const BulkImportOptions& opt, ScanJobInfo* info,
                                      std::function<bool()> shouldStop)
{
    auto stop = [&] { return shouldStop != nullptr && shouldStop(); };
    auto wanted = [&] (const juce::File& f) { return (opt.sfz && f.hasFileExtension ("sfz")) || (opt.sf2 && f.hasFileExtension ("sf2")); };
    const auto base = normalise (opt.baseDir);
    if (info) { Lock l (mutex); info->bulk = true; info->collecting = true; }

    // 1. Find the files, each once, remembering the folder it was found from (for the keep-folders layout).
    struct Item { juce::File file, root; };
    std::vector<Item> items;
    std::set<juce::String> seen;
    bool cancelled = false;
    auto addFile = [&] (const juce::File& f, const juce::File& root)
    {
        if (wanted (f) && seen.insert (f.getFullPathName()).second) items.push_back ({ f, root });
    };
    for (auto& src : sources)
    {
        if (cancelled || (cancelled = stop())) break;
        if (src.existsAsFile()) { addFile (src, src.getParentDirectory()); continue; }
        if (! src.isDirectory()) continue;
        int n = 0;
        for (auto& entry : juce::RangedDirectoryIterator (src, opt.recursive, "*", juce::File::findFiles))
        {
            addFile (entry.getFile(), src);
            if ((++n & 127) == 0)
            {
                if ((cancelled = stop())) break;
                if (info) { Lock l (mutex); info->filesTotal = (int) items.size(); info->scanning = entry.getFile().getParentDirectory().getFullPathName(); }
            }
        }
    }
    std::sort (items.begin(), items.end(), [] (const Item& a, const Item& b) { return a.file.getFullPathName() < b.file.getFullPathName(); });
    if (info) { Lock l (mutex); info->collecting = false; info->filesTotal = (int) items.size(); }

    // 2. Lookups, so each new instrument costs a set lookup instead of a pass over the whole library.
    std::set<juce::String> existing, names;
    {
        Lock l (mutex);
        for (auto& [id, in] : instruments)
        {
            existing.insert (opt.skipExisting ? instrumentKey (in.file, in.index) : in.directory + "\n" + instrumentKey (in.file, in.index));
            names.insert (in.directory + "\n" + in.name);
        }
    }

    // 3. Read each file's instruments outside the lock, categorise them, then add them.
    int added = 0, failed = 0, skipped = 0, scanned = 0;
    CategoryCounts counts {};
    for (auto& item : items)
    {
        if (cancelled || (cancelled = stop())) break;
        if (info) { Lock l (mutex); info->scanning = item.file.getFullPathName(); }
        const auto& f = item.file;
        std::vector<InstrumentInfo> infos;
        juce::String error;
        const auto* loader = FormatRegistry::instance().loaderFor (f);
        if (loader == nullptr || ! loader->listInstruments (f, infos, error) || infos.empty()) ++failed;
        else
        {
            const auto now = juce::Time::getCurrentTime();
            const bool sf2 = f.hasFileExtension ("sf2");
            const auto context = sf2 ? f.getFileNameWithoutExtension() : f.getParentDirectory().getFileName();
            std::vector<LibraryInstrument> fresh;
            for (int i = 0; i < (int) infos.size(); ++i)
            {
                const auto& src = infos[(size_t) i];
                LibraryInstrument in;
                in.name = (infos.size() > 1 || src.name.isNotEmpty()) ? src.name.replaceCharacter ('/', '-') : f.getFileNameWithoutExtension();
                if (in.name.trim().isEmpty()) in.name = f.getFileNameWithoutExtension();
                in.file = f;
                in.index = i;
                in.formatFamily = src.formatFamily;
                in.formatVersion = src.formatVersion;
                in.size = f.getSize();
                in.created = in.modified = now;
                in.description = src.description;
                in.isDrum = src.isDrum || f.getFileName().containsIgnoreCase ("drum") || f.getFileName().containsIgnoreCase ("kit");
                in.product = src.product;
                in.artists = src.artists;
                in.bank = src.bank;
                in.program = src.program;
                classify (in, (int) infos.size());
                switch (opt.layout)
                {
                    case BulkImportOptions::Layout::byCategory:   in.directory = join (base, categoryName (in.category)); break;
                    case BulkImportOptions::Layout::singleFolder: in.directory = base; break;
                    case BulkImportOptions::Layout::keepFolders:
                    {
                        in.directory = join (base, item.root.getFileName().isNotEmpty() ? item.root.getFileName() : juce::String ("Imported"));
                        const auto rel = f.getParentDirectory().getRelativePathFrom (item.root).replaceCharacter ('\\', '/');
                        if (rel.isNotEmpty() && rel != "." && ! rel.startsWith ("..")) in.directory = normalise (in.directory + "/" + rel);
                        break;
                    }
                }
                fresh.push_back (std::move (in));
            }

            Lock l (mutex);
            for (auto& in : fresh)
            {
                const auto key = opt.skipExisting ? instrumentKey (in.file, in.index) : in.directory + "\n" + instrumentKey (in.file, in.index);
                if (! existing.insert (key).second) { ++skipped; continue; }
                ensureDirectoryLocked (in.directory);
                in.name = uniqueIn (names, in.directory, in.name, context);
                names.insert (in.directory + "\n" + in.name);
                in.id = nextId++;
                ++counts[(size_t) in.category];
                instruments[in.id] = std::move (in);
                ++added;
            }
        }
        ++scanned;
        if (info)
        {
            Lock l (mutex);
            info->filesScanned = scanned;
            info->status = items.empty() ? 100 : juce::jmin (99, (int) (100.0 * scanned / (double) items.size()));
            info->added = added; info->failed = failed; info->skipped = skipped;
            info->categories = counts;
        }
    }

    if (info)
    {
        Lock l (mutex);
        info->added = added; info->failed = failed; info->skipped = skipped; info->categories = counts;
        info->filesScanned = scanned;
        info->cancelled = cancelled;
        info->collecting = false;
        info->status = 100;
        info->scanning = {};
        info->finished = true;
    }
    return added;
}

struct InstrumentLibrary::BulkJob final : public juce::ThreadPoolJob
{
    BulkJob (InstrumentLibrary& o, int id, juce::Array<juce::File> s, BulkImportOptions opt)
        : ThreadPoolJob ("Library bulk import"), owner (o), jobId (id), sources (std::move (s)), options (std::move (opt)) {}
    JobStatus runJob() override
    {
        ScanJobInfo* info = nullptr;
        { Lock l (owner.mutex); info = &owner.jobs[jobId]; }
        owner.bulkImportRun (sources, options, info, [this, info]
        {
            if (shouldExit()) return true;
            Lock l (owner.mutex);
            return info->cancelRequested;
        });
        owner.save();
        owner.changed();
        return jobHasFinished;
    }
    InstrumentLibrary& owner;
    int jobId;
    juce::Array<juce::File> sources;
    BulkImportOptions options;
};

int InstrumentLibrary::bulkImport (const juce::Array<juce::File>& sources, const BulkImportOptions& options, bool async, ScanJobInfo* infoOut)
{
    if (! async)
    {
        ScanJobInfo info;
        const int n = bulkImportRun (sources, options, &info, {});
        if (infoOut != nullptr) *infoOut = info;
        changed();
        return n;
    }
    int id;
    {
        Lock l (mutex);
        id = nextJobId++;
        jobs[id].id = id;
        jobs[id].bulk = true;
        jobs[id].collecting = true;
        bulkJobId = id;
    }
    scanPool.addJob (new BulkJob (*this, id, sources, options), true);
    return id;
}

bool InstrumentLibrary::cancelJob (int jobId)
{
    Lock l (mutex);
    auto it = jobs.find (jobId);
    if (it == jobs.end() || it->second.finished) return false;
    it->second.cancelRequested = true;
    return true;
}

int InstrumentLibrary::lastBulkJob() const { Lock l (mutex); return bulkJobId; }

ScanJobInfo InstrumentLibrary::jobInfo (int jobId) const
{
    Lock l (mutex);
    auto it = jobs.find (jobId);
    return it == jobs.end() ? ScanJobInfo {} : it->second;
}

bool InstrumentLibrary::waitForJob (int jobId, int timeoutMs)
{
    const auto until = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
    while (juce::Time::getMillisecondCounter() < until)
    {
        if (jobInfo (jobId).finished) return true;
        juce::Thread::sleep (5);
    }
    return false;
}

std::vector<LibraryInstrument> InstrumentLibrary::find (const juce::String& dirIn, const LibraryQuery& q) const
{
    Lock l (mutex);
    const auto dir = normalise (dirIn);
    std::vector<LibraryInstrument> out;
    for (auto& [id, in] : instruments)
    {
        if (q.recursive ? ! isInside (in.directory, dir) : in.directory != dir) continue;
        if (! textMatches (in.name, q.name) || ! textMatches (in.description, q.description)
            || ! textMatches (in.product, q.product) || ! textMatches (in.artists, q.artists) || ! textMatches (in.keywords, q.keywords))
            continue;
        if (q.sizeMin >= 0 && in.size < q.sizeMin) continue;
        if (q.sizeMax >= 0 && in.size > q.sizeMax) continue;
        if (q.isDrum >= 0 && in.isDrum != (q.isDrum == 1)) continue;
        if (! q.formatFamilies.isEmpty() && ! q.formatFamilies.contains (in.formatFamily, true)) continue;
        if (q.category >= 0 && (int) in.category != q.category) continue;
        out.push_back (in);
    }
    std::sort (out.begin(), out.end(), [] (auto& a, auto& b) { return a.name.compareNatural (b.name) < 0; });
    return out;
}

std::vector<LibraryInstrument> InstrumentLibrary::findLostFiles() const
{
    Lock l (mutex);
    std::vector<LibraryInstrument> out;
    for (auto& [id, in] : instruments) if (! in.file.existsAsFile()) out.push_back (in);
    return out;
}

int InstrumentLibrary::relinkFile (const juce::File& oldFile, const juce::File& newFile)
{
    int n = 0;
    { Lock l (mutex); for (auto& [id, in] : instruments) if (in.file == oldFile) { in.file = newFile; ++n; } }
    if (n > 0) changed();
    return n;
}

void InstrumentLibrary::format()
{
    {
        Lock l (mutex);
        instruments.clear(); dirs.clear();
        auto now = juce::Time::getCurrentTime();
        dirs["/"] = { "/", {}, now, now };
        nextId = 1;
    }
    changed();
}

int InstrumentLibrary::instrumentCount() const { Lock l (mutex); return (int) instruments.size(); }

bool InstrumentLibrary::save() const
{
    if (storage == juce::File()) return false;
    juce::DynamicObject::Ptr root = new juce::DynamicObject();
    juce::Array<juce::var> dirArr, instArr;
    {
        Lock l (mutex);
        for (auto& [p, d] : dirs)
        {
            auto o = new juce::DynamicObject();
            o->setProperty ("path", d.path); o->setProperty ("description", d.description);
            o->setProperty ("created", d.created.toISO8601 (true)); o->setProperty ("modified", d.modified.toISO8601 (true));
            dirArr.add (juce::var (o));
        }
        for (auto& [id, in] : instruments)
        {
            auto o = new juce::DynamicObject();
            o->setProperty ("id", in.id); o->setProperty ("dir", in.directory); o->setProperty ("name", in.name);
            o->setProperty ("file", in.file.getFullPathName()); o->setProperty ("index", in.index);
            o->setProperty ("format", in.formatFamily); o->setProperty ("version", in.formatVersion);
            o->setProperty ("size", (juce::int64) in.size);
            o->setProperty ("created", in.created.toISO8601 (true)); o->setProperty ("modified", in.modified.toISO8601 (true));
            o->setProperty ("description", in.description); o->setProperty ("drum", in.isDrum);
            o->setProperty ("product", in.product); o->setProperty ("artists", in.artists); o->setProperty ("keywords", in.keywords);
            if (in.bank >= 0) o->setProperty ("bank", in.bank);
            if (in.program >= 0) o->setProperty ("program", in.program);
            o->setProperty ("category", categoryName (in.category));
            o->setProperty ("categoryManual", in.categoryManual);
            o->setProperty ("categoryWhy", in.categoryReason);
            instArr.add (juce::var (o));
        }
        root->setProperty ("version", 1);
        root->setProperty ("nextId", nextId);
    }
    root->setProperty ("directories", dirArr);
    root->setProperty ("instruments", instArr);
    storage.getParentDirectory().createDirectory();
    return storage.replaceWithText (juce::JSON::toString (juce::var (root.get())));
}

bool InstrumentLibrary::load()
{
    if (! storage.existsAsFile()) return false;
    auto v = juce::JSON::parse (storage);
    if (! v.isObject()) return false;
    Lock l (mutex);
    dirs.clear(); instruments.clear();
    std::vector<int> unclassified;
    auto now = juce::Time::getCurrentTime();
    dirs["/"] = { "/", {}, now, now };
    if (auto* arr = v["directories"].getArray())
        for (auto& d : *arr)
        {
            LibraryDirectory dir { normalise (d["path"].toString()), d["description"].toString(),
                                   juce::Time::fromISO8601 (d["created"].toString()), juce::Time::fromISO8601 (d["modified"].toString()) };
            dirs[dir.path] = dir;
        }
    if (auto* arr = v["instruments"].getArray())
        for (auto& o : *arr)
        {
            LibraryInstrument in;
            in.id = o["id"]; in.directory = normalise (o["dir"].toString()); in.name = o["name"].toString();
            in.file = juce::File (o["file"].toString()); in.index = o["index"];
            in.formatFamily = o["format"].toString(); in.formatVersion = o["version"].toString();
            in.size = (juce::int64) o["size"];
            in.created = juce::Time::fromISO8601 (o["created"].toString()); in.modified = juce::Time::fromISO8601 (o["modified"].toString());
            in.description = o["description"].toString(); in.isDrum = o["drum"];
            in.product = o["product"].toString(); in.artists = o["artists"].toString(); in.keywords = o["keywords"].toString();
            in.bank = o.getProperty ("bank", -1);
            in.program = o.getProperty ("program", -1);
            if (in.bank < 0 && in.formatFamily.equalsIgnoreCase ("SF2")) parseBankProgram (in.description, in.bank, in.program);
            bool known = false;
            in.category = categoryFromName (o["category"].toString(), &known);
            in.categoryManual = known && (bool) o["categoryManual"];
            in.categoryReason = o["categoryWhy"].toString();
            if (! known) unclassified.push_back (in.id);
            instruments[in.id] = in;
            ensureDirectoryLocked (in.directory);
        }
    // Libraries saved before categories existed: categorise once on load.
    if (! unclassified.empty())
    {
        const auto presets = presetsPerFileLocked();
        for (int id : unclassified)
        {
            auto& in = instruments[id];
            const auto it = presets.find (in.file.getFullPathName());
            classify (in, it != presets.end() ? it->second : 1);
        }
    }
    nextId = juce::jmax ((int) v["nextId"], 1);
    for (auto& [id, in] : instruments) nextId = juce::jmax (nextId, id + 1);
    return true;
}

// ------------------------------------------------------------------------------------------------

Favourites::Favourites (juce::File storageFile) : storage (std::move (storageFile)) { load(); }

int Favourites::addList (const juce::String& name, const juce::String& description)
{
    data.push_back ({ name, description, {} });
    sendChangeMessage();
    return (int) data.size() - 1;
}

bool Favourites::removeList (int i)
{
    if (! juce::isPositiveAndBelow (i, (int) data.size())) return false;
    data.erase (data.begin() + i); sendChangeMessage(); return true;
}

bool Favourites::renameList (int i, const juce::String& name)
{
    if (! juce::isPositiveAndBelow (i, (int) data.size())) return false;
    data[(size_t) i].name = name; sendChangeMessage(); return true;
}

bool Favourites::addItem (int list, const Item& item)
{
    if (! juce::isPositiveAndBelow (list, (int) data.size())) return false;
    data[(size_t) list].items.push_back (item); sendChangeMessage(); return true;
}

bool Favourites::removeItem (int list, int item)
{
    if (! juce::isPositiveAndBelow (list, (int) data.size())) return false;
    auto& items = data[(size_t) list].items;
    if (! juce::isPositiveAndBelow (item, (int) items.size())) return false;
    items.erase (items.begin() + item); sendChangeMessage(); return true;
}

bool Favourites::moveItem (int list, int item, int delta)
{
    if (! juce::isPositiveAndBelow (list, (int) data.size())) return false;
    auto& items = data[(size_t) list].items;
    const int to = juce::jlimit (0, (int) items.size() - 1, item + delta);
    if (! juce::isPositiveAndBelow (item, (int) items.size()) || to == item) return false;
    auto it = items[(size_t) item];
    items.erase (items.begin() + item);
    items.insert (items.begin() + to, it);
    sendChangeMessage();
    return true;
}

bool Favourites::moveList (int i, int delta)
{
    const int to = juce::jlimit (0, (int) data.size() - 1, i + delta);
    if (! juce::isPositiveAndBelow (i, (int) data.size()) || to == i) return false;
    auto l = data[(size_t) i];
    data.erase (data.begin() + i);
    data.insert (data.begin() + to, l);
    sendChangeMessage();
    return true;
}

bool Favourites::save() const
{
    if (storage == juce::File()) return false;
    juce::XmlElement root ("Favourites");
    for (auto& l : data)
    {
        auto* le = root.createNewChildElement ("List");
        le->setAttribute ("name", l.name);
        le->setAttribute ("description", l.description);
        for (auto& it : l.items)
        {
            auto* ie = le->createNewChildElement ("Item");
            ie->setAttribute ("name", it.name);
            ie->setAttribute ("file", it.file.getFullPathName());
            ie->setAttribute ("index", it.index);
        }
    }
    storage.getParentDirectory().createDirectory();
    return root.writeTo (storage);
}

bool Favourites::load()
{
    auto xml = juce::XmlDocument::parse (storage);
    if (xml == nullptr || ! xml->hasTagName ("Favourites")) return false;
    data.clear();
    for (auto* le : xml->getChildWithTagNameIterator ("List"))
    {
        List l { le->getStringAttribute ("name"), le->getStringAttribute ("description"), {} };
        for (auto* ie : le->getChildWithTagNameIterator ("Item"))
            l.items.push_back ({ ie->getStringAttribute ("name"), juce::File (ie->getStringAttribute ("file")), ie->getIntAttribute ("index") });
        data.push_back (std::move (l));
    }
    return true;
}

} // namespace linus
