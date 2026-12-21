#pragma once

#include "engine/DiskStreamer.h"
#include "engine/Instrument.h"
#include "engine/Types.h"
#include "engine/Voice.h"
#include "fx/Effects.h"
#include "fx/MasterEq.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>

namespace linus
{

/** FX send of a sampler channel (F-18). Settings are atomics written by the message thread;
    the level is also written by the audio thread when its MIDI controller moves. */
struct FxSendState
{
    std::atomic<bool> active { false };
    std::atomic<int> controller { 91 };      // MIDI CC 0..127
    std::atomic<float> level { 0.0f };       // linear factor
    std::atomic<int> outputBus { -1 };       // aux bus (0..7); -1 = last enabled aux bus (F-18 default)
    std::atomic<int> chain { -1 };           // send effect chain, -1 = none (straight to bus)
    std::atomic<int> chainPosition { 0 };
    float smoothed = 0.0f;                   // audio thread only
};

/** Per sampler channel state shared between message and audio thread (F-12, F-14..F-16). */
struct ChannelState
{
    // --- written by the message thread
    std::atomic<bool> active { false };
    std::atomic<const Instrument*> instrument { nullptr };
    std::atomic<float> volume { 1.0f };          // linear factor (F-16)
    std::atomic<float> instrumentGain { 1.0f };  // per-entry volume from MIDI instrument maps (F-20)
    std::atomic<bool> mute { false }, solo { false };
    std::atomic<int> midiChannel { kMidiChannelOmni };
    std::atomic<int> outputBus { 0 };            // 0 = main, 1..7 = aux
    std::atomic<int> mapId { kMapNone };
    std::atomic<bool> resetRequested { false };
    std::array<FxSendState, kMaxFxSends> sends;

    // --- written by the audio thread (telemetry, F-07/F-08/F-26)
    std::atomic<int> voiceCount { 0 }, streamCount { 0 };
    std::atomic<float> peak { 0.0f };
    std::atomic<juce::uint32> midiActivity { 0 };
    std::atomic<juce::uint64> heldKeys[2] { {0}, {0} };
    std::atomic<int> lastKeyswitch { -1 };

    // --- audio thread only
    const Instrument* seen = nullptr;
    bool sustainPedal = false;
    float pitchBendCents = 0.0f;
    int bankMsb = 0, bankLsb = 0;
    std::array<juce::uint8, 128> noteVelocity {};
    std::array<bool, 128> keyDown {};
    std::array<juce::uint32, 128> roundRobin {};
    int keyswitch = -1;
};

/** Send effect chain (F-19): effects in series; chains run in parallel; sends enter at any position. */
struct ChainState
{
    std::atomic<bool> active { false };
    std::atomic<int> outputBus { 0 };
    std::array<std::atomic<EffectInstance*>, kMaxChainSlots> slots;
    ChainState() { for (auto& s : slots) s.store (nullptr); }
};

/** Program change request from the audio thread to the message thread (F-20). */
struct ProgramChangeRequest { int channel, bank, program; };

/** The sampling engine: voice pool, sampler channels, routing, sends and chains.
    All public `set...` style access happens through the atomics above (written by `Sampler`);
    `process` is the only audio-thread entry point. */
class Engine
{
public:
    Engine();
    ~Engine();

    void prepare (double sampleRate, int maxBlock);
    void release();

    /** Audio thread. `outputs[b]` points to the L/R channels of output bus b, or nullptr if the bus is disabled
        (its signal then goes to the main bus). Buses must be cleared by the caller or are overwritten here. */
    void process (std::array<std::array<float*, 2>, kNumOutputBuses>& outputs, int numSamples, const juce::MidiBuffer& midi) noexcept;

    ChannelState& channel (int i) noexcept { return channels[(size_t) i]; }
    const ChannelState& channel (int i) const noexcept { return channels[(size_t) i]; }
    ChainState& chain (int i) noexcept { return chains[(size_t) i]; }
    const ChainState& chain (int i) const noexcept { return chains[(size_t) i]; }
    DiskStreamer& streamer() noexcept { return diskStreamer; }

    // Settings (message thread)
    std::atomic<int> voiceLimit { kDefaultVoiceLimit };   // F-08
    std::atomic<int> streamLimit { kDefaultStreamLimit }; // F-07
    std::atomic<float> globalVolume { 1.0f };             // F-17
    std::atomic<int> pitchBendRange { 2 };                // semitones
    std::atomic<bool> cubicInterpolation { true };
    std::atomic<double> hostBpm { 120.0 };                // written by the processor each block; tempo-synced effects read it

    /** General EQ on the main output, before the master volume (settings are atomics inside). */
    MasterEq masterEq;

    // Telemetry (audio thread writes)
    std::atomic<int> totalVoices { 0 }, peakVoices { 0 }, totalStreams { 0 };
    std::atomic<float> cpuLoad { 0.0f };                  // 0..1 of the block's real-time budget
    std::atomic<juce::uint64> voicesStolen { 0 }, streamLimitHits { 0 };
    std::atomic<float> busPeak[kNumOutputBuses] {};

    /** Program change requests waiting for the message thread. */
    juce::AbstractFifo programFifo { 64 };
    std::array<ProgramChangeRequest, 64> programRequests {};

    double getSampleRate() const noexcept { return sampleRate; }
    void resetPeakVoices() noexcept { peakVoices.store (totalVoices.load()); }

private:
    void renderSegment (int start, int num) noexcept;
    void handleMidi (const juce::MidiMessage& m) noexcept;
    void noteOn (ChannelState& ch, int chIdx, int key, int vel) noexcept;
    void noteOff (ChannelState& ch, int chIdx, int key) noexcept;
    void startVoice (int chIdx, ChannelState& ch, const Instrument& inst, const Region& r, int key, int vel, bool releaseTrigger) noexcept;
    Voice* allocateVoice (int chIdx) noexcept;
    void releaseVoice (Voice& v) noexcept;
    void fadeVoice (Voice& v, float seconds = 0.005f) noexcept;
    void freeVoice (Voice& v) noexcept;
    void renderVoice (Voice& v, float* outL, float* outR, int num) noexcept;
    float fetch (Voice& v, juce::int64 frame, int c) noexcept;
    void killChannelVoices (int chIdx, bool fade) noexcept;
    void mixAndRoute (std::array<std::array<float*, 2>, kNumOutputBuses>& outputs, int offset, int num) noexcept;

    double sampleRate = 44100.0;
    std::array<ChannelState, kMaxChannels> channels;
    std::array<ChainState, kMaxChains> chains;
    std::array<Voice, kVoicePoolSize> voices;
    DiskStreamer diskStreamer;
    juce::uint64 stampCounter = 0;
    juce::uint64 eventStartStamp = 0;   // voices started by the current MIDI event have stamps >= this
    juce::Random rng { 0x4c696e75 };

    // Scratch buffers (allocated in the constructor, sized kMaxSubBlock)
    juce::AudioBuffer<float> channelBuf { kMaxChannels * 2, kMaxSubBlock };
    juce::AudioBuffer<float> busBuf { kNumOutputBuses * 2, kMaxSubBlock };
    juce::AudioBuffer<float> chainIn { kMaxChains * kMaxChainSlots * 2, kMaxSubBlock };
    juce::AudioBuffer<float> chainWork { 2, kMaxSubBlock };
};

} // namespace linus
