#pragma once

#include "engine/Engine.h"
#include "formats/FormatLoader.h"
#include "library/InstrumentMaps.h"

#include <juce_events/juce_events.h>

#include <deque>
#include <map>
#include <mutex>

namespace linus
{

/** State change notification (F-28). Mirrors the LSCP event names; `id` is the channel / map / effect id. */
struct SamplerEvent
{
    enum class Type
    {
        channelCount, channelInfo, fxSendCount, fxSendInfo, effectInstanceCount, effectInstanceInfo,
        chainCount, chainInfo, mapCount, mapInfo, midiInstrumentInfo, globalInfo, log, sessionLoaded
    };
    Type type;
    int id = -1;
    int sub = -1;           // e.g. FX send id within a channel
};

/** Snapshot of a sampler channel, field names as in LSCP GET CHANNEL INFO (F-12). */
struct ChannelInfo
{
    int id = -1;
    juce::String engineName;
    juce::File instrumentFile;
    int instrumentIndex = 0;
    juce::String instrumentName;
    int instrumentStatus = kStatusNothingLoaded;   // 0..100, -1 nothing, < -1 error
    juce::String loadError;
    int midiChannel = kMidiChannelOmni;
    float volume = 1.0f;
    bool mute = false, mutedBySolo = false, solo = false;
    int outputBus = 0;
    int mapSetting = kMapNone;
    int voices = 0, streams = 0;
};

struct FxSendInfo
{
    int id = -1;
    juce::String name;
    int controller = 91;
    float level = 0.0f;
    int outputBus = -1;     // -1 = last enabled aux
    int chain = -1, chainPosition = 0;
};

struct LogLine
{
    enum class Level { info, warning, error };
    Level level;
    juce::String text;
    juce::Time time;
};

/** The sampler's command API (F-01, F-27): every UI action, session load and LSCP command goes through here.
    All methods are for the message thread, except `process`, which is the audio thread entry point.
    Methods return `Result` (OK / WRN / ERR like LSCP). */
class Sampler : private juce::Timer
{
public:
    Sampler();
    ~Sampler() override;

    // ---- audio
    void prepare (double sampleRate, int maxBlock);
    void releaseResources();
    void process (std::array<std::array<float*, 2>, kNumOutputBuses>& outputs, int numSamples, const juce::MidiBuffer& midi) noexcept
    {
        engine.process (outputs, numSamples, midi);
    }
    Engine& getEngine() noexcept { return engine; }

    /** Applies finished loads, program changes and deferred deletes. Called by a 30 Hz timer, or by tests. */
    void pump();
    /** Frees instruments/effects waiting for the audio thread to let go of them. `force` skips the delay (tests, shutdown). */
    void collectGarbage (bool force);
    /** Blocks until all background loads finished and were applied (tests / offline rendering). */
    bool waitForLoads (int timeoutMs);

    // ---- channels (F-12..F-16)
    Result addChannel (int preferredId = -1);
    Result removeChannel (int ch);
    Result resetChannel (int ch);
    Result reset();
    std::vector<int> channelIds() const;
    bool isChannel (int ch) const;
    ChannelInfo getChannelInfo (int ch) const;
    Result loadInstrument (int ch, const juce::File& file, int index, bool modal = false);
    Result setChannelVolume (int ch, float factor);
    Result setChannelMute (int ch, bool mute);
    Result setChannelSolo (int ch, bool solo);
    Result setChannelMidiChannel (int ch, int midiChannel);   // 0..15 or kMidiChannelOmni
    Result setChannelOutputBus (int ch, int bus);              // 0 main, 1..7 aux
    Result setChannelMap (int ch, int mapSetting);             // kMapNone / kMapDefault / id
    InstrumentPtr channelInstrument (int ch) const;
    /** Session restore: remember a file that couldn't be loaded so the UI can offer to relink it. */
    void markLoadFailed (int ch, const juce::File& file, int index, const juce::String& error);
    juce::StringArray channelWarnings (int ch) const;

    // ---- FX sends (F-18)
    Result createFxSend (int ch, int controller, const juce::String& name = {});
    Result destroyFxSend (int ch, int send);
    std::vector<int> fxSendIds (int ch) const;
    FxSendInfo getFxSendInfo (int ch, int send) const;
    Result setFxSendName (int ch, int send, const juce::String& name);
    Result setFxSendLevel (int ch, int send, float level);
    Result setFxSendController (int ch, int send, int controller);
    Result setFxSendOutputBus (int ch, int send, int bus);
    Result setFxSendEffect (int ch, int send, int chain, int position);
    Result removeFxSendEffect (int ch, int send);

    // ---- effects and send chains (F-19)
    Result createEffect (const juce::String& type);
    Result destroyEffect (int effectId);
    std::vector<int> effectIds() const;
    EffectInstance* getEffect (int effectId) const;
    Result setEffectParam (int effectId, int param, float value);
    Result addChain (int outputBus = 0);
    Result removeChain (int chain);
    std::vector<int> chainIds() const;
    Result appendChainEffect (int chain, int effectId);
    Result insertChainEffect (int chain, int position, int effectId);
    Result removeChainEffect (int chain, int position);
    Result setChainOutputBus (int chain, int bus);
    std::vector<int> chainEffects (int chain) const;   // effect id per position, -1 = empty
    int chainOutputBus (int chain) const;

    // ---- global (F-07, F-08, F-17)
    Result setGlobalVolume (float v);
    Result setVoiceLimit (int voices);
    Result setStreamLimit (int streams);
    float globalVolume() const { return engine.globalVolume.load(); }
    int voiceLimit() const { return engine.voiceLimit.load(); }
    int streamLimit() const { return engine.streamLimit.load(); }

    // ---- MIDI instrument maps (F-20)
    InstrumentMaps& maps() noexcept { return instrumentMaps; }
    Result addMap (const juce::String& name);
    Result removeMap (int id);
    Result mapInstrument (int map, int bank, int program, const MapEntry& entry);
    Result unmapInstrument (int map, int bank, int program);
    /** Instruments held in memory by maps (ON_DEMAND_HOLD after first use, PERSISTENT always). */
    int cachedMapInstrumentCount() const;

    // ---- log + events (F-28)
    struct Listener { virtual ~Listener() = default; virtual void samplerEvent (const SamplerEvent&) = 0; };
    void addListener (Listener* l) { listeners.add (l); }
    void removeListener (Listener* l) { listeners.remove (l); }
    void log (LogLine::Level level, const juce::String& text);
    std::vector<LogLine> logLines() const;

    /** Session restore support: clears everything (channels, sends, effects, chains, maps). */
    void clearAll();
    void notify (SamplerEvent::Type t, int id = -1, int sub = -1);

private:
    void timerCallback() override { pump(); }
    struct LoadJob;
    struct Completion
    {
        int channel; juce::uint64 ticket; std::shared_ptr<const Instrument> instrument;
        juce::String error; juce::StringArray warnings; float gain; bool forMapCache; juce::String cacheKey;
    };
    void applyCompletion (Completion& c);
    void setChannelInstrument (int ch, InstrumentPtr inst, float gain);
    void handleProgramChange (const ProgramChangeRequest& r);
    void startLoad (int ch, const juce::File& file, int index, float gain, bool forCache);
    std::shared_ptr<Instrument> loadNow (const juce::File& file, int index, juce::String& error, juce::StringArray& warnings, std::atomic<int>* status);
    static juce::String cacheKeyFor (const juce::File& f, int index) { return f.getFullPathName() + "#" + juce::String (index); }
    void retire (InstrumentPtr p);
    bool validChannel (int ch) const { return ch >= 0 && ch < kMaxChannels && engine.channel (ch).active.load(); }

    Engine engine;
    double sampleRate = 44100.0;
    int maxBlock = 512;

    std::array<InstrumentPtr, kMaxChannels> instruments;
    std::array<juce::String, kMaxChannels> loadErrors;
    std::array<juce::StringArray, kMaxChannels> warnings;
    std::array<juce::File, kMaxChannels> pendingFile;
    std::array<int, kMaxChannels> pendingIndex {};
    std::array<std::atomic<int>, kMaxChannels> status;
    std::array<juce::uint64, kMaxChannels> ticket {};
    std::array<std::array<juce::String, kMaxFxSends>, kMaxChannels> sendNames;

    std::map<int, std::unique_ptr<EffectInstance>> effects;
    int nextEffectId = 0;

    InstrumentMaps instrumentMaps;
    std::map<juce::String, InstrumentPtr> mapCache;          // HOLD / PERSISTENT instruments

    juce::ThreadPool loaderPool { 2 };
    std::mutex completionMutex;
    std::vector<Completion> completions;
    std::atomic<int> pendingLoads { 0 };

    struct Retired { InstrumentPtr instrument; std::unique_ptr<EffectInstance> effect; double time; };
    std::vector<Retired> graveyard;

    std::deque<LogLine> logBuffer;
    juce::ListenerList<Listener> listeners;
};

} // namespace linus
