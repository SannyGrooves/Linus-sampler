#include "plugin/PluginProcessor.h"
#include "plugin/PluginEditor.h"

namespace linus
{

juce::AudioProcessor::BusesProperties LinusSamplerProcessor::makeBusesProperties()
{
    // F-15 / F-18: one main stereo output plus N auxiliary stereo outputs (disabled by default),
    // so sampler channels and FX sends can be routed to separate host mixer channels.
    auto props = BusesProperties().withOutput ("Main", juce::AudioChannelSet::stereo(), true);

    for (int i = 0; i < numAuxStereoBuses; ++i)
        props = props.withOutput ("Aux " + juce::String (i + 1), juce::AudioChannelSet::stereo(), false);

    return props;
}

LinusSamplerProcessor::LinusSamplerProcessor()
    : AudioProcessor (makeBusesProperties())
{
}

void LinusSamplerProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    maxBlockSize = samplesPerBlock;
}

void LinusSamplerProcessor::releaseResources() {}

bool LinusSamplerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (! layouts.inputBuses.isEmpty())
        return false;

    if (layouts.outputBuses.isEmpty() || layouts.outputBuses.size() > 1 + numAuxStereoBuses)
        return false;

    // Main output must be stereo.
    if (layouts.outputBuses.getReference (0) != juce::AudioChannelSet::stereo())
        return false;

    // Aux outputs are either disabled or stereo.
    for (int i = 1; i < layouts.outputBuses.size(); ++i)
    {
        const auto& set = layouts.outputBuses.getReference (i);
        if (! set.isDisabled() && set != juce::AudioChannelSet::stereo())
            return false;
    }

    return true;
}

void LinusSamplerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    // Real-time thread: no allocation, no locks, no I/O (development-prompt §3.4).
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused (midi);
    buffer.clear();
}

juce::AudioProcessorEditor* LinusSamplerProcessor::createEditor()
{
    return new LinusSamplerEditor (*this);
}

void LinusSamplerProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree state ("LinusSamplerState");
    state.setProperty ("stateVersion", stateVersion, nullptr);
    state.setProperty ("appVersion", JucePlugin_VersionString, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void LinusSamplerProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        const auto state = juce::ValueTree::fromXml (*xml);
        if (! state.hasType ("LinusSamplerState"))
            return;
        // Phase 7 restores the full session here; Phase 0 only validates the envelope.
    }
}

} // namespace linus

// JUCE plugin entry point
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new linus::LinusSamplerProcessor();
}
