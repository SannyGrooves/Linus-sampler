#include "plugin/PluginProcessor.h"
#include "plugin/PluginEditor.h"
#include "session/Session.h"

namespace linus
{

juce::AudioProcessor::BusesProperties LinusSamplerProcessor::makeBusesProperties()
{
    // F-15 / F-18: one main stereo output plus N auxiliary stereo outputs (disabled by default).
    auto props = BusesProperties().withOutput ("Main", juce::AudioChannelSet::stereo(), true);
    for (int i = 0; i < numAuxStereoBuses; ++i)
        props = props.withOutput ("Aux " + juce::String (i + 1), juce::AudioChannelSet::stereo(), false);
    return props;
}

LinusSamplerProcessor::LinusSamplerProcessor()
    : AudioProcessor (makeBusesProperties())
{
    merged.ensureSize (8192);
    sampler.addChannel();   // a new instance starts with one empty channel
}

LinusSamplerProcessor::~LinusSamplerProcessor()
{
    lscpServer.reset();
}

void LinusSamplerProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    merged.ensureSize (8192);
    sampler.prepare (sampleRate, samplesPerBlock);
}

void LinusSamplerProcessor::releaseResources() { sampler.releaseResources(); }

bool LinusSamplerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (! layouts.inputBuses.isEmpty()) return false;
    if (layouts.outputBuses.isEmpty() || layouts.outputBuses.size() > 1 + numAuxStereoBuses) return false;
    if (layouts.outputBuses.getReference (0) != juce::AudioChannelSet::stereo()) return false;
    for (int i = 1; i < layouts.outputBuses.size(); ++i)
    {
        const auto& set = layouts.outputBuses.getReference (i);
        if (! set.isDisabled() && set != juce::AudioChannelSet::stereo()) return false;
    }
    return true;
}

void LinusSamplerProcessor::injectMidi (const juce::MidiMessage& m)
{
    if (m.getRawDataSize() > 3) return;
    int s1, n1, s2, n2;
    injectFifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 == 0) return;
    auto& r = injectData[(size_t) s1];
    r.size = m.getRawDataSize();
    std::memcpy (r.bytes, m.getRawData(), (size_t) r.size);
    injectFifo.finishedWrite (1);
}

void LinusSamplerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    // Real-time thread: no allocation, no locks, no I/O (development-prompt §3.4).
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();

    // Merge host MIDI with notes from the on-screen keyboard (preallocated buffer, no allocation).
    merged.clear();
    for (const auto meta : midi) merged.addEvent (meta.data, meta.numBytes, meta.samplePosition);
    int s1, n1, s2, n2;
    injectFifo.prepareToRead (injectFifo.getNumReady(), s1, n1, s2, n2);
    for (int i = 0; i < n1; ++i) merged.addEvent (injectData[(size_t) (s1 + i)].bytes, injectData[(size_t) (s1 + i)].size, 0);
    for (int i = 0; i < n2; ++i) merged.addEvent (injectData[(size_t) (s2 + i)].bytes, injectData[(size_t) (s2 + i)].size, 0);
    injectFifo.finishedRead (n1 + n2);

    std::array<std::array<float*, 2>, kNumOutputBuses> outputs {};
    for (int b = 0; b < juce::jmin (getBusCount (false), kNumOutputBuses); ++b)
    {
        auto* bus = getBus (false, b);
        if (bus == nullptr || ! bus->isEnabled()) continue;
        auto bb = getBusBuffer (buffer, false, b);
        if (bb.getNumChannels() < 2) continue;
        outputs[(size_t) b] = { bb.getWritePointer (0), bb.getWritePointer (1) };
    }
    if (outputs[0][0] == nullptr) return;

    // Host tempo for tempo-synced effects (Groove Delay sync); 120 BPM when the host gives none.
    double bpm = 120.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm()) bpm = *b;
    sampler.getEngine().hostBpm.store (bpm >= 20.0 && bpm <= 400.0 ? bpm : 120.0, std::memory_order_relaxed);

    sampler.process (outputs, n, merged);
    midi.clear();
}

juce::AudioProcessorEditor* LinusSamplerProcessor::createEditor()
{
    return new LinusSamplerEditor (*this);
}

bool LinusSamplerProcessor::setLscpServerEnabled (bool enabled, int port)
{
    uiState.setProperty ("lscpEnabled", enabled, nullptr);
    uiState.setProperty ("lscpPort", port, nullptr);
    if (! enabled) { lscpServer.reset(); return true; }
    if constexpr (! lscpServerAvailable) return false;   // not built in
    if (lscpServer == nullptr) lscpServer = std::make_unique<LscpServer> (sampler);
    const bool ok = lscpServer->start (port);
    sampler.log (ok ? LogLine::Level::warning : LogLine::Level::error,
                 ok ? "LSCP server listening on 127.0.0.1:" + juce::String (port) + " (no authentication: local use only)"
                    : "LSCP server could not listen on port " + juce::String (port));
    return ok;
}

void LinusSamplerProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = session::save (sampler, uiState).createXml())
        copyXmlToBinary (*xml, destData);
}

void LinusSamplerProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) return;
    const auto state = juce::ValueTree::fromXml (*xml);
    if (! state.hasType ("LinusSamplerState") || (int) state.getProperty ("stateVersion", 1) < 2) return;
    auto extra = session::load (sampler, state, false);
    if (extra.isValid() && extra.hasType ("UiState"))
    {
        uiState.copyPropertiesAndChildrenFrom (extra, nullptr);
        if ((bool) uiState.getProperty ("lscpEnabled", false))
            setLscpServerEnabled (true, (int) uiState.getProperty ("lscpPort", LscpServer::kDefaultPort));
    }
}

} // namespace linus

// JUCE plugin entry point
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new linus::LinusSamplerProcessor();
}
