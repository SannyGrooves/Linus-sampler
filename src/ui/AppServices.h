#pragma once

#include "content/DemoContent.h"
#include "library/InstrumentLibrary.h"

#include <juce_data_structures/juce_data_structures.h>

namespace linus
{

/** Process-wide services shared by every editor: instrument library, favourites, settings, demo content.
    Stored in <user app data>/LinusSampler. Use via juce::SharedResourcePointer<AppServices>. */
class AppServices
{
public:
    AppServices();
    ~AppServices();

    static juce::File dataFolder();

    InstrumentLibrary& library() { return *lib; }
    Favourites& favourites() { return *favs; }
    juce::PropertiesFile& settings() { return *props; }

    /** Installs the generated demo instruments on first use and adds them to the library and favourites.
        Runs on a background thread; `done` is called on the message thread. */
    void ensureDemoContent (std::function<void (juce::File)> done);
    juce::File demoFolder() const { return demo::defaultFolder(); }
    bool demoReady() const { return demoInstalled.load(); }

private:
    std::unique_ptr<InstrumentLibrary> lib;
    std::unique_ptr<Favourites> favs;
    std::unique_ptr<juce::PropertiesFile> props;
    std::atomic<bool> demoInstalled { false };
    juce::ThreadPool worker { 1 };
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
};

} // namespace linus
