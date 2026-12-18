#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace linus
{

/** Phase 0 processor: correct bus layout, MIDI input, silent output.
    The engine (Phase 1+) plugs in behind this class; the processor stays a thin wrapper. */
class LinusSamplerProcessor final : public juce::AudioProcessor
{
public:
    static constexpr int numAuxStereoBuses = LINUS_NUM_AUX_STEREO;

    LinusSamplerProcessor();
    ~LinusSamplerProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    /** Version of the serialised state format (F-23). Bumped whenever the format changes. */
    static constexpr int stateVersion = 1;

private:
    static BusesProperties makeBusesProperties();

    double currentSampleRate = 0.0;
    int maxBlockSize = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LinusSamplerProcessor)
};

} // namespace linus
