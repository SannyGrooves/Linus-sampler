#pragma once

#include <juce_core/juce_core.h>

#include <array>

namespace linus
{

/** Instrument categories for the library browser, in General MIDI family order. Stored in the library by name. */
enum class Category : int
{
    piano, mallets, keys, guitar, bass, strings, choir, brass, woodwinds,
    synthLead, synthPad, synthFx, world, percussion, drums, soundFx, other,
    count
};

constexpr int kNumCategories = (int) Category::count;
using CategoryCounts = std::array<int, (size_t) kNumCategories>;

/** Display name, also used as the library folder name when importing into category folders ("Keys & Organ"). */
juce::String categoryName (Category c);
/** Inverse of categoryName (case-insensitive). Unknown names give Category::other and set ok to false. */
Category categoryFromName (const juce::String& name, bool* ok = nullptr);
inline Category categoryAt (int index) { return juce::isPositiveAndBelow (index, kNumCategories) ? (Category) index : Category::other; }

/** General MIDI family of a melodic program (0-127). */
Category categoryForGmProgram (int program);

/** What the classifier looks at. Folders are the instrument's folders on disk (nearest first) and library folder names. */
struct CategoryInput
{
    juce::String name;            // instrument / preset name
    juce::String fileName;        // file name without extension
    juce::StringArray folders;
    juce::String formatFamily;    // "SFZ", "SF2"
    bool isDrum = false;
    int bank = -1, program = -1;  // SoundFont preset, -1 if unknown
    int presetsInFile = 1;
};

struct Classification
{
    Category category = Category::other;
    juce::String reason;          // e.g. "name contains \"violin\""
};

/** Picks a category: SoundFont drum bank, then keywords in the name, then the General MIDI program of a SoundFont
    preset, then keywords in the file name, the drum flag, and the folder names. Deterministic and cheap. */
Classification classifyInstrument (const CategoryInput& in);

/** Lower-case words of `text` with a space before and after each: "EPiano_2" -> " e piano 2 ". Splits on
    punctuation, camelCase and letter/digit boundaries. */
juce::String categoryWords (const juce::String& text);

} // namespace linus
