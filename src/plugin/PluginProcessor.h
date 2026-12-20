#pragma once

#include "control/LscpServer.h"
#include "LinusConfig.h"
#include "control/Sampler.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace linus
{

/** Thin JUCE wrapper around the Sampler: buses, MIDI, state. All sampler logic lives in src/control and src/engine. */
class LinusSamplerProcessor final : public juce::AudioProcessor
{
public:
    static constexpr int numAuxStereoBuses = LINUS_NUM_AUX_STEREO;

    LinusSamplerProcessor();
    ~LinusSamplerProcessor() override;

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
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    /** Version of the serialised state format (F-23). */
    static constexpr int stateVersion = 2;

    Sampler& getSampler() noexcept { return sampler; }

    /** Message thread: queue a MIDI message (e.g. from the on-screen keyboard) for the next audio block (F-26). */
    void injectMidi (const juce::MidiMessage& m);

    /** UI / app settings stored with the session (selected channel, LSCP server, ...). */
    juce::ValueTree uiState { "UiState" };

    /** True when this build includes the LSCP network server (CMake ENABLE_LSCP_SERVER). */
    static constexpr bool lscpServerAvailable = LINUS_ENABLE_LSCP_SERVER != 0;
    bool setLscpServerEnabled (bool enabled, int port = LscpServer::kDefaultPort);
    bool isLscpServerRunning() const { return lscpServer != nullptr && lscpServer->isRunning(); }

private:
    static BusesProperties makeBusesProperties();

    Sampler sampler;
    std::unique_ptr<LscpServer> lscpServer;
    juce::MidiBuffer merged;

    struct RawMidi { juce::uint8 bytes[3]; int size; };
    juce::AbstractFifo injectFifo { 256 };
    std::array<RawMidi, 256> injectData {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LinusSamplerProcessor)
};

} // namespace linus
