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

    EffectParam (juce::String n, float mn, float mx, float def, juce::String u = {})
        : name (std::move (n)), minValue (mn), maxValue (mx), defaultValue (def), unit (std::move (u)), value (def) {}
    void set (float v) noexcept { value.store (juce::jlimit (minValue, maxValue, v)); }
    float get() const noexcept { return value.load(); }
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

    int numParams() const noexcept { return (int) params.size(); }
    EffectParam& param (int i) { return *params[(size_t) i]; }
    EffectParam* findParam (const juce::String& name);

    std::atomic<bool> inUse { false };  // in a chain: can't be destroyed or inserted twice (F-19)
    std::atomic<bool> bypass { false };

protected:
    EffectInstance (juce::String t) : type (std::move (t)) {}
    EffectParam& addParam (juce::String n, float mn, float mx, float def, juce::String unit = {});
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
    /** Creates an effect by type name (case-insensitive). Returns nullptr for unknown types. */
    static std::unique_ptr<EffectInstance> create (const juce::String& type, int id);
};

} // namespace linus
