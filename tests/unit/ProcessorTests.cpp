#include <catch2/catch_test_macros.hpp>

#include "plugin/PluginProcessor.h"
#include "support/AllocGuard.h"

#include <juce_events/juce_events.h>

using linus::LinusSamplerProcessor;
using linus::test::AllocGuard;
using linus::test::ScopedAudioThread;

namespace
{
juce::AudioChannelSet stereo()   { return juce::AudioChannelSet::stereo(); }
juce::AudioChannelSet disabled() { return juce::AudioChannelSet::disabled(); }
}

TEST_CASE ("Processor exposes main stereo out plus disabled aux buses", "[processor][F-15]")
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    LinusSamplerProcessor p;

    REQUIRE (p.getBusCount (true) == 0);
    REQUIRE (p.getBusCount (false) == 1 + LinusSamplerProcessor::numAuxStereoBuses);
    REQUIRE (p.getBus (false, 0)->isEnabled());
    REQUIRE (p.getBus (false, 0)->getCurrentLayout() == stereo());

    for (int i = 1; i < p.getBusCount (false); ++i)
        REQUIRE_FALSE (p.getBus (false, i)->isEnabled());

    REQUIRE (p.acceptsMidi());
    REQUIRE_FALSE (p.producesMidi());
    REQUIRE (p.getTotalNumOutputChannels() == 2);
}

TEST_CASE ("Bus layout rules", "[processor][F-15]")
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    LinusSamplerProcessor p;
    const int nAux = LinusSamplerProcessor::numAuxStereoBuses;

    juce::AudioProcessor::BusesLayout layout;
    layout.outputBuses.add (stereo());
    for (int i = 0; i < nAux; ++i) layout.outputBuses.add (disabled());

    SECTION ("main stereo, aux disabled is supported")
    {
        REQUIRE (p.checkBusesLayoutSupported (layout));
    }
    SECTION ("all aux enabled as stereo is supported")
    {
        for (int i = 1; i <= nAux; ++i) layout.outputBuses.getReference (i) = stereo();
        REQUIRE (p.checkBusesLayoutSupported (layout));
    }
    SECTION ("mono main is rejected")
    {
        layout.outputBuses.getReference (0) = juce::AudioChannelSet::mono();
        REQUIRE_FALSE (p.checkBusesLayoutSupported (layout));
    }
    SECTION ("mono aux is rejected")
    {
        layout.outputBuses.getReference (1) = juce::AudioChannelSet::mono();
        REQUIRE_FALSE (p.checkBusesLayoutSupported (layout));
    }
    SECTION ("audio inputs are rejected")
    {
        layout.inputBuses.add (stereo());
        REQUIRE_FALSE (p.checkBusesLayoutSupported (layout));
    }
}

TEST_CASE ("processBlock outputs silence without allocating", "[processor][realtime]")
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    LinusSamplerProcessor p;

    constexpr int blockSize = 512;
    p.setRateAndBufferSizeDetails (48000.0, blockSize);
    p.prepareToPlay (48000.0, blockSize);

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    midi.ensureSize (256);

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        juce::FloatVectorOperations::fill (buffer.getWritePointer (ch), 0.5f, blockSize);
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);

    AllocGuard::reset();
    {
        ScopedAudioThread audio;
        for (int i = 0; i < 100; ++i)
            p.processBlock (buffer, midi);
    }

    REQUIRE (AllocGuard::audioThreadAllocations() == 0);
    REQUIRE (AllocGuard::audioThreadFrees() == 0);
    REQUIRE (buffer.getMagnitude (0, blockSize) == 0.0f);

    p.releaseResources();
}

TEST_CASE ("State round-trips through get/setStateInformation", "[processor][F-23]")
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    LinusSamplerProcessor p;

    juce::MemoryBlock state;
    p.getStateInformation (state);
    REQUIRE (state.getSize() > 0);

    auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
    REQUIRE (xml != nullptr);
    REQUIRE (xml->hasTagName ("LinusSamplerState"));
    REQUIRE (xml->getIntAttribute ("stateVersion") == LinusSamplerProcessor::stateVersion);
    REQUIRE (xml->getChildByName ("Channels") != nullptr);
    CHECK (xml->getChildByName ("Channels")->getNumChildElements() == 1);   // a new instance has one empty channel

    LinusSamplerProcessor q;
    q.setStateInformation (state.getData(), (int) state.getSize());   // must not crash

    const char garbage[] = "not a valid state";
    q.setStateInformation (garbage, (int) sizeof (garbage));          // must be ignored safely
    CHECK (q.getSampler().channelIds().size() == 1);
}
