#pragma once

#include "control/Sampler.h"
#include "ui/AppServices.h"

namespace linus
{
class LinusSamplerProcessor;

/** What UI components need from the editor. Components only change the sampler through its command API
    and only learn about changes through events and telemetry (F-01, F-28). */
struct UiContext
{
    virtual ~UiContext() = default;
    virtual LinusSamplerProcessor& processor() = 0;
    virtual Sampler& sampler() = 0;
    virtual AppServices& services() = 0;

    virtual int selectedChannel() const = 0;
    virtual void selectChannel (int ch) = 0;
    /** Loads into `ch`, or into a new channel if ch < 0. */
    virtual void loadIntoChannel (int ch, const juce::File& file, int index) = 0;
    virtual void showLoadDialog (int ch) = 0;
    virtual void showEffects (int ch) = 0;
    virtual void showMasterEq() = 0;
    /** The detailed library browser: page 0 browse by category, 1 bulk import. */
    virtual void showLibraryBrowser (int page) = 0;
    virtual void showSettings() = 0;
    virtual void setStatus (const juce::String& text) = 0;
};

} // namespace linus
