#pragma once

#include "ui/UiContext.h"

namespace linus::ui
{

/** Drag descriptions used inside the editor:
      "instrument:<library id>"         an instrument from the library tree
      "file:<index>:<absolute path>"    an instrument file (favourites)  */
inline juce::String makeFileDragDescription (const juce::File& f, int index)
{
    return "file:" + juce::String (index) + ":" + f.getFullPathName();
}

inline bool resolveDragPayload (UiContext& ctx, const juce::var& description, juce::File& file, int& index)
{
    const auto s = description.toString();
    if (s.startsWith ("instrument:"))
    {
        LibraryInstrument inst;
        if (! ctx.services().library().getInstrument (s.fromFirstOccurrenceOf (":", false, false).getIntValue(), inst)) return false;
        file = inst.file; index = inst.index;
        return true;
    }
    if (s.startsWith ("file:"))
    {
        const auto rest = s.fromFirstOccurrenceOf (":", false, false);
        index = rest.upToFirstOccurrenceOf (":", false, false).getIntValue();
        file = juce::File (rest.fromFirstOccurrenceOf (":", false, false));
        return true;
    }
    return false;
}

inline bool isInstrumentFile (const juce::String& path)
{
    return juce::File (path).hasFileExtension ("sfz;sf2;gig");
}

} // namespace linus::ui
