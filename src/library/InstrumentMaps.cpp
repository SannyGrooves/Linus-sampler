#include "library/InstrumentMaps.h"

namespace linus
{

int InstrumentMaps::addMap (const juce::String& name)
{
    const int id = nextId++;
    auto& m = maps[id];
    m.id = id;
    m.name = name.isNotEmpty() ? name : "Map " + juce::String (id);
    if (defaultId < 0) defaultId = id;    // the first map is the default map
    return id;
}

bool InstrumentMaps::removeMap (int id)
{
    if (maps.erase (id) == 0) return false;
    if (defaultId == id) defaultId = maps.empty() ? -1 : maps.begin()->first;
    return true;
}

void InstrumentMaps::removeAll() { maps.clear(); defaultId = -1; }

bool InstrumentMaps::renameMap (int id, const juce::String& name)
{
    auto* m = get (id);
    if (m == nullptr) return false;
    m->name = name;
    return true;
}

bool InstrumentMaps::setDefaultMap (int id)
{
    if (get (id) == nullptr) return false;
    defaultId = id;
    return true;
}

std::vector<int> InstrumentMaps::ids() const
{
    std::vector<int> v;
    for (auto& [id, m] : maps) v.push_back (id);
    return v;
}

InstrumentMap* InstrumentMaps::get (int id)
{
    auto it = maps.find (id);
    return it == maps.end() ? nullptr : &it->second;
}

const InstrumentMap* InstrumentMaps::get (int id) const
{
    auto it = maps.find (id);
    return it == maps.end() ? nullptr : &it->second;
}

bool InstrumentMaps::map (int id, int bank, int program, const MapEntry& entry)
{
    auto* m = get (id);
    if (m == nullptr || bank < 0 || bank > 16383 || program < 0 || program > 127) return false;
    m->entries[{ bank, program }] = entry;
    return true;
}

bool InstrumentMaps::unmap (int id, int bank, int program)
{
    auto* m = get (id);
    return m != nullptr && m->entries.erase ({ bank, program }) > 0;
}

bool InstrumentMaps::clear (int id)
{
    auto* m = get (id);
    if (m == nullptr) return false;
    m->entries.clear();
    return true;
}

void InstrumentMaps::clearAll() { for (auto& [id, m] : maps) m.entries.clear(); }

const MapEntry* InstrumentMaps::find (int id, int bank, int program) const
{
    auto* m = get (id);
    if (m == nullptr) return nullptr;
    auto it = m->entries.find ({ bank, program });
    return it == m->entries.end() ? nullptr : &it->second;
}

int InstrumentMaps::resolve (int setting) const
{
    if (setting == kMapNone) return -1;
    if (setting == kMapDefault) return defaultId;
    return get (setting) != nullptr ? setting : -1;
}

juce::ValueTree InstrumentMaps::toValueTree() const
{
    juce::ValueTree t ("Maps");
    t.setProperty ("default", defaultId, nullptr);
    for (auto& [id, m] : maps)
    {
        juce::ValueTree mt ("Map");
        mt.setProperty ("id", id, nullptr);
        mt.setProperty ("name", m.name, nullptr);
        for (auto& [key, e] : m.entries)
        {
            juce::ValueTree et ("Entry");
            et.setProperty ("bank", key.first, nullptr);
            et.setProperty ("program", key.second, nullptr);
            et.setProperty ("engine", e.engine, nullptr);
            et.setProperty ("file", e.file.getFullPathName(), nullptr);
            et.setProperty ("index", e.index, nullptr);
            et.setProperty ("volume", e.volume, nullptr);
            et.setProperty ("mode", toString (e.mode), nullptr);
            et.setProperty ("name", e.name, nullptr);
            mt.appendChild (et, nullptr);
        }
        t.appendChild (mt, nullptr);
    }
    return t;
}

void InstrumentMaps::fromValueTree (const juce::ValueTree& t)
{
    maps.clear();
    defaultId = -1;
    nextId = 0;
    for (auto mt : t)
    {
        if (! mt.hasType ("Map")) continue;
        const int id = mt.getProperty ("id");
        auto& m = maps[id];
        m.id = id;
        m.name = mt.getProperty ("name").toString();
        nextId = juce::jmax (nextId, id + 1);
        for (auto et : mt)
        {
            MapEntry e;
            e.engine = et.getProperty ("engine", "sfz").toString();
            e.file = juce::File (et.getProperty ("file").toString());
            e.index = et.getProperty ("index", 0);
            e.volume = et.getProperty ("volume", 1.0f);
            const auto mode = et.getProperty ("mode").toString();
            e.mode = mode == "PERSISTENT" ? LoadMode::persistent : mode == "ON_DEMAND_HOLD" ? LoadMode::onDemandHold : LoadMode::onDemand;
            e.name = et.getProperty ("name").toString();
            m.entries[{ (int) et.getProperty ("bank"), (int) et.getProperty ("program") }] = e;
        }
    }
    const int def = t.getProperty ("default", -1);
    defaultId = get (def) != nullptr ? def : (maps.empty() ? -1 : maps.begin()->first);
}

} // namespace linus
