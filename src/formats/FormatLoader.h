#pragma once

#include "engine/Instrument.h"

#include <atomic>
#include <functional>
#include <memory>
#include <vector>

namespace linus
{

/** Context passed to a loader: progress reporting, cancellation and collected warnings (F-13). */
struct LoadContext
{
    std::function<void (float)> progress;          // 0..1, called from the loader thread
    const std::atomic<bool>* cancel = nullptr;
    juce::StringArray warnings;                    // unsupported features (mirrors LSCP WRN)
    SamplePool::Options sampleOptions;

    bool cancelled() const { return cancel != nullptr && cancel->load(); }
    void report (float p) { if (progress) progress (juce::jlimit (0.0f, 1.0f, p)); }
};

/** One instrument file format (F-06). The registry asks each loader in turn; the first that
    accepts a file handles it, like LinuxSampler asking its engines. */
class FormatLoader
{
public:
    virtual ~FormatLoader() = default;

    /** Engine name as in LSCP: "sfz", "sf2", "gig". */
    virtual juce::String engineName() const = 0;
    virtual juce::String description() const = 0;
    virtual bool canLoad (const juce::File& file) const = 0;

    /** Lists the instruments in a file (F-09). Returns false and sets `error` on failure. */
    virtual bool listInstruments (const juce::File& file, std::vector<InstrumentInfo>& out, juce::String& error) const = 0;

    /** Loads instrument `index` of `file`. Returns nullptr and sets `error` on failure. */
    virtual std::shared_ptr<Instrument> load (const juce::File& file, int index, LoadContext& ctx, juce::String& error) const = 0;
};

class FormatRegistry
{
public:
    static FormatRegistry& instance();

    const FormatLoader* loaderFor (const juce::File& file) const;
    const FormatLoader* loaderByEngine (const juce::String& engine) const;
    const std::vector<std::unique_ptr<FormatLoader>>& loaders() const { return all; }

    /** File-chooser pattern for every supported format, e.g. "*.sfz;*.sf2;*.gig". */
    juce::String wildcard() const;

private:
    FormatRegistry();
    std::vector<std::unique_ptr<FormatLoader>> all;
};

std::unique_ptr<FormatLoader> makeSfzLoader();
std::unique_ptr<FormatLoader> makeSf2Loader();
std::unique_ptr<FormatLoader> makeGigLoader();

/** Parses an SFZ-style note name ("c4" = 60, "f#3", "eb-1") or number. Returns -1 if invalid. */
int parseNoteName (const juce::String& text, int noteOffset = 0);

} // namespace linus
