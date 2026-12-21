#pragma once

#include <juce_dsp/juce_dsp.h>

#include <atomic>
#include <memory>
#include <vector>

namespace linus
{

/** One parameter ("input control") of an effect instance (F-19). Values are set from the message
    thread and read lock-free by the audio thread. */
struct EffectParam
{
    juce::String name;
    float minValue = 0.0f, maxValue = 1.0f, defaultValue = 0.0f;
    juce::String unit;
    std::atomic<float> value { 0.0f };
    /** Non-empty for a switch / selector: the value is an index 0..choices.size() - 1. */
    juce::StringArray choices;
    /** Knob skew (JUCE Slider skew factor); < 1 gives the low end of the range more travel. UI only. */
    float skew = 1.0f;

    EffectParam (juce::String n, float mn, float mx, float def, juce::String u = {})
        : name (std::move (n)), minValue (mn), maxValue (mx), defaultValue (def), unit (std::move (u)), value (def) {}
    void set (float v) noexcept
    {
        v = juce::jlimit (minValue, maxValue, v);
        value.store (choices.isEmpty() ? v : std::round (v));
    }
    float get() const noexcept { return value.load(); }
    int getIndex() const noexcept { return juce::roundToInt (value.load()); }
    bool isChoice() const noexcept { return ! choices.isEmpty(); }
};

/** Built-in send effect (F-19). The rebuild ships its own effects instead of hosting LADSPA (D-013). */
class EffectInstance
{
public:
    virtual ~EffectInstance() = default;

    const juce::String& getType() const noexcept { return type; }
    int getId() const noexcept { return id; }

    virtual void prepare (double sampleRate, int maxBlock) = 0;
    virtual void reset() = 0;
    /** Audio thread. Processes the stereo signal in place. Must not allocate or lock. */
    virtual void process (float* left, float* right, int numSamples) noexcept = 0;
    /** Audio thread, before `process`: the host tempo (120 when the host gives none). For tempo-synced effects. */
    virtual void setTempo (double /*bpm*/) noexcept {}

    int numParams() const noexcept { return (int) params.size(); }
    EffectParam& param (int i) { return *params[(size_t) i]; }
    EffectParam* findParam (const juce::String& name);

    std::atomic<bool> inUse { false };  // in a chain: can't be destroyed or inserted twice (F-19)
    std::atomic<bool> bypass { false };

protected:
    EffectInstance (juce::String t) : type (std::move (t)) {}
    EffectParam& addParam (juce::String n, float mn, float mx, float def, juce::String unit = {}, float skew = 1.0f);
    EffectParam& addChoice (juce::String n, const juce::StringArray& choices, int def);
    std::vector<std::unique_ptr<EffectParam>> params;

private:
    friend class EffectFactory;
    juce::String type;
    int id = -1;
};

class EffectFactory
{
public:
    static juce::StringArray availableTypes();
    static juce::String descriptionFor (const juce::String& type);
    /** Section of the effect menu: "Reverb", "Delay", "Modulation", "Dynamics" or "EQ". */
    static juce::String categoryFor (const juce::String& type);
    /** The main reverb and delay (used by the quick "Add reverb / delay chain" commands). */
    static constexpr const char* mainReverb = "R3 Verb";
    static constexpr const char* mainDelay = "Groove Delay";
    /** Creates an effect by type name (case-insensitive). Returns nullptr for unknown types. */
    static std::unique_ptr<EffectInstance> create (const juce::String& type, int id);
};

} // namespace linus
