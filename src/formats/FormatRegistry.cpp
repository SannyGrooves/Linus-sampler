#include "formats/FormatLoader.h"

namespace linus
{

FormatRegistry& FormatRegistry::instance()
{
    static FormatRegistry r;
    return r;
}

FormatRegistry::FormatRegistry()
{
    all.push_back (makeSfzLoader());
    all.push_back (makeSf2Loader());
    all.push_back (makeGigLoader());
}

const FormatLoader* FormatRegistry::loaderFor (const juce::File& file) const
{
    for (auto& l : all) if (l->canLoad (file)) return l.get();
    return nullptr;
}

const FormatLoader* FormatRegistry::loaderByEngine (const juce::String& engine) const
{
    for (auto& l : all) if (l->engineName().equalsIgnoreCase (engine)) return l.get();
    return nullptr;
}

juce::String FormatRegistry::wildcard() const { return "*.sfz;*.sf2;*.gig"; }

int parseNoteName (const juce::String& textIn, int noteOffset)
{
    auto text = textIn.trim().toLowerCase();
    if (text.isEmpty()) return -1;
    if (text.containsOnly ("-0123456789"))
        return juce::jlimit (-1, 127, text.getIntValue() + noteOffset);

    static const int semis[] = { 9, 11, 0, 2, 4, 5, 7 }; // a b c d e f g
    const auto letter = text[0];
    if (letter < 'a' || letter > 'g') return -1;
    int semi = semis[letter - 'a'];
    int i = 1;
    if (i < text.length() && (text[i] == '#' || text[i] == 's')) { ++semi; ++i; }
    else if (i < text.length() && text[i] == 'b') { --semi; ++i; }
    const auto octText = text.substring (i);
    if (octText.isEmpty() || ! octText.containsOnly ("-0123456789")) return -1;
    const int note = (octText.getIntValue() + 1) * 12 + semi + noteOffset;
    return (note < 0 || note > 127) ? -1 : note;
}

// ------------------------------------------------------------------------------------------------
// GIG: deferred (development-prompt §3.1 gate). The loader exists so .gig files produce a clear
// error instead of "unknown format", and so the engine list matches LSCP ("gig", "sfz", "sf2").
// ------------------------------------------------------------------------------------------------
namespace
{
class GigLoader final : public FormatLoader
{
public:
    juce::String engineName() const override { return "gig"; }
    juce::String description() const override { return "GigaSampler Format Engine (not available yet)"; }
    bool canLoad (const juce::File& f) const override { return f.hasFileExtension ("gig"); }
    bool listInstruments (const juce::File&, std::vector<InstrumentInfo>&, juce::String& error) const override
    {
        error = "GigaStudio (.gig) support is not available yet: it is waiting for an approved, clean-room documentation source.";
        return false;
    }
    std::shared_ptr<Instrument> load (const juce::File& f, int, LoadContext& ctx, juce::String& error) const override
    {
        std::vector<InstrumentInfo> dummy;
        listInstruments (f, dummy, error);
        juce::ignoreUnused (ctx);
        return nullptr;
    }
};
} // namespace

std::unique_ptr<FormatLoader> makeGigLoader() { return std::make_unique<GigLoader>(); }

} // namespace linus
