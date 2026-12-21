#include "control/Sampler.h"

namespace linus
{

static constexpr double kRetireSeconds = 2.0;   // audio thread lets go of swapped objects well within this

Sampler::Sampler()
{
    for (auto& s : status) s.store (kStatusNothingLoaded);
    if (juce::MessageManager::getInstanceWithoutCreating() != nullptr)
        startTimerHz (30);
}

Sampler::~Sampler()
{
    stopTimer();
    loaderPool.removeAllJobs (true, 10000);
    engine.streamer().stop();
    for (int i = 0; i < kMaxChannels; ++i)
    {
        engine.channel (i).active.store (false);
        engine.channel (i).instrument.store (nullptr);
    }
    for (int c = 0; c < kMaxChains; ++c)
        for (auto& s : engine.chain (c).slots) s.store (nullptr);
}

void Sampler::prepare (double sr, int block)
{
    sampleRate = sr;
    maxBlock = juce::jmax (block, kMaxSubBlock);
    for (auto& [id, fx] : effects) fx->prepare (sr, kMaxSubBlock);
    engine.prepare (sr, block);
}

void Sampler::releaseResources() { engine.release(); }

// ------------------------------------------------------------------------------------------------
// Events + log
// ------------------------------------------------------------------------------------------------

void Sampler::notify (SamplerEvent::Type t, int id, int sub)
{
    const SamplerEvent e { t, id, sub };
    listeners.call ([&e] (Listener& l) { l.samplerEvent (e); });
}

void Sampler::log (LogLine::Level level, const juce::String& text)
{
    logBuffer.push_back ({ level, text, juce::Time::getCurrentTime() });
    while (logBuffer.size() > 500) logBuffer.pop_front();
    notify (SamplerEvent::Type::log);
}

std::vector<LogLine> Sampler::logLines() const { return { logBuffer.begin(), logBuffer.end() }; }

// ------------------------------------------------------------------------------------------------
// Garbage + pump
// ------------------------------------------------------------------------------------------------

void Sampler::retire (InstrumentPtr p)
{
    if (p != nullptr) graveyard.push_back ({ std::move (p), nullptr, juce::Time::getMillisecondCounterHiRes() * 0.001 });
}

void Sampler::collectGarbage (bool force)
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    graveyard.erase (std::remove_if (graveyard.begin(), graveyard.end(),
                                     [&] (const Retired& r) { return force || now - r.time > kRetireSeconds; }),
                     graveyard.end());
}

void Sampler::pump()
{
    std::vector<Completion> done;
    {
        std::lock_guard<std::mutex> lock (completionMutex);
        done.swap (completions);
    }
    for (auto& c : done) applyCompletion (c);

    int s1, n1, s2, n2;
    engine.programFifo.prepareToRead (engine.programFifo.getNumReady(), s1, n1, s2, n2);
    for (int i = 0; i < n1; ++i) handleProgramChange (engine.programRequests[(size_t) (s1 + i)]);
    for (int i = 0; i < n2; ++i) handleProgramChange (engine.programRequests[(size_t) (s2 + i)]);
    engine.programFifo.finishedRead (n1 + n2);

    // ON_DEMAND map instruments: drop cached entries no channel uses (shared_ptr use_count == 1).
    for (auto it = mapCache.begin(); it != mapCache.end();)
    {
        bool keep = it->second.use_count() > 1;
        for (auto id : instrumentMaps.ids())
            if (auto* m = instrumentMaps.get (id))
                for (auto& [k, e] : m->entries)
                    if (cacheKeyFor (e.file, e.index) == it->first && e.mode != LoadMode::onDemand) keep = true;
        it = keep ? std::next (it) : mapCache.erase (it);
    }

    collectGarbage (false);
}

bool Sampler::waitForLoads (int timeoutMs)
{
    const auto until = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
    for (;;)
    {
        pump();
        bool empty;
        { std::lock_guard<std::mutex> lock (completionMutex); empty = completions.empty(); }
        if (pendingLoads.load() == 0 && empty) { pump(); return true; }
        if (juce::Time::getMillisecondCounter() > until) return false;
        juce::Thread::sleep (2);
    }
}

// ------------------------------------------------------------------------------------------------
// Loading (F-13)
// ------------------------------------------------------------------------------------------------

std::shared_ptr<Instrument> Sampler::loadNow (const juce::File& file, int index, juce::String& error, juce::StringArray& warns, std::atomic<int>* st)
{
    const auto* loader = FormatRegistry::instance().loaderFor (file);
    if (loader == nullptr) { error = "Unsupported file format: " + file.getFileName(); return nullptr; }
    LoadContext ctx;
    if (st != nullptr) ctx.progress = [st] (float p) { st->store (juce::jlimit (0, 99, (int) (p * 100.0f))); };
    auto inst = loader->load (file, index, ctx, error);
    warns = ctx.warnings;
    return inst;
}

struct Sampler::LoadJob final : public juce::ThreadPoolJob
{
    LoadJob (Sampler& s, int c, juce::uint64 t, juce::File f, int i, float g, bool cache)
        : ThreadPoolJob ("Load " + f.getFileName()), owner (s), channel (c), tkt (t), file (std::move (f)), index (i), gain (g), forCache (cache) {}

    JobStatus runJob() override
    {
        Completion c { channel, tkt, nullptr, {}, {}, gain, forCache, cacheKeyFor (file, index) };
        auto inst = owner.loadNow (file, index, c.error, c.warnings, channel >= 0 ? &owner.status[(size_t) channel] : nullptr);
        c.instrument = std::move (inst);
        {
            std::lock_guard<std::mutex> lock (owner.completionMutex);
            owner.completions.push_back (std::move (c));
        }
        owner.pendingLoads.fetch_sub (1);
        return jobHasFinished;
    }

    Sampler& owner;
    int channel; juce::uint64 tkt; juce::File file; int index; float gain; bool forCache;
};

void Sampler::startLoad (int ch, const juce::File& file, int index, float gain, bool forCache)
{
    juce::uint64 t = 0;
    if (ch >= 0)
    {
        t = ++ticket[(size_t) ch];
        status[(size_t) ch].store (0);
        pendingFile[(size_t) ch] = file;
        pendingIndex[(size_t) ch] = index;
        loadErrors[(size_t) ch].clear();
        notify (SamplerEvent::Type::channelInfo, ch);
    }
    pendingLoads.fetch_add (1);
    loaderPool.addJob (new LoadJob (*this, ch, t, file, index, gain, forCache), true);
}

Result Sampler::loadInstrument (int ch, const juce::File& file, int index, bool modal)
{
    if (! validChannel (ch)) return Result::error (101, "Invalid sampler channel");
    // Sanity checks run synchronously, before any background work (F-13).
    if (! file.existsAsFile()) return Result::error (102, ("File not found: " + file.getFullPathName()).toRawUTF8());
    const auto* loader = FormatRegistry::instance().loaderFor (file);
    if (loader == nullptr) return Result::error (103, "Unsupported instrument format");
    std::vector<InstrumentInfo> infos;
    juce::String err;
    if (! loader->listInstruments (file, infos, err)) return Result::error (104, err.toRawUTF8());
    if (index < 0 || index >= (int) infos.size()) return Result::error (105, "Instrument index out of range");

    if (modal)
    {
        juce::StringArray warns;
        ++ticket[(size_t) ch];
        status[(size_t) ch].store (0);
        auto inst = loadNow (file, index, err, warns, &status[(size_t) ch]);
        if (inst == nullptr)
        {
            status[(size_t) ch].store (-2);
            loadErrors[(size_t) ch] = err;
            log (LogLine::Level::error, "Channel " + juce::String (ch) + ": " + err);
            return Result::error (106, err.toRawUTF8());
        }
        warnings[(size_t) ch] = warns;
        setChannelInstrument (ch, std::move (inst), 1.0f);
        for (auto& w : warns) log (LogLine::Level::warning, file.getFileName() + ": " + w);
        return warns.isEmpty() ? Result::success() : Result::warning (107, warns[0].toRawUTF8());
    }

    startLoad (ch, file, index, 1.0f, false);
    return Result::success();
}

void Sampler::setChannelInstrument (int ch, InstrumentPtr inst, float gain)
{
    auto& cs = engine.channel (ch);
    cs.instrumentGain.store (gain);
    cs.instrument.store (inst.get(), std::memory_order_release);
    retire (std::move (instruments[(size_t) ch]));
    instruments[(size_t) ch] = std::move (inst);
    status[(size_t) ch].store (instruments[(size_t) ch] != nullptr ? 100 : kStatusNothingLoaded);
    notify (SamplerEvent::Type::channelInfo, ch);
}

void Sampler::applyCompletion (Completion& c)
{
    if (c.forMapCache && c.instrument != nullptr)
        mapCache[c.cacheKey] = c.instrument;

    if (c.channel < 0) return;
    const auto ch = (size_t) c.channel;
    if (c.ticket != ticket[ch] || ! validChannel (c.channel)) return;   // superseded by a newer load

    if (c.instrument == nullptr)
    {
        status[ch].store (-2);
        loadErrors[ch] = c.error;
        log (LogLine::Level::error, "Channel " + juce::String (c.channel + 1) + ": " + c.error);
        notify (SamplerEvent::Type::channelInfo, c.channel);
        return;
    }
    warnings[ch] = c.warnings;
    for (auto& w : c.warnings) log (LogLine::Level::warning, c.instrument->file.getFileName() + ": " + w);
    const auto loadedName = c.instrument->info.name;
    const auto regionCount = (int) c.instrument->regions.size();
    setChannelInstrument (c.channel, std::move (c.instrument), c.gain);
    log (LogLine::Level::info, "Channel " + juce::String (c.channel + 1) + ": loaded " + loadedName + " (" + juce::String (regionCount) + (regionCount == 1 ? " region" : " regions")
                                   + (c.warnings.isEmpty() ? juce::String (")") : ", " + juce::String (c.warnings.size()) + " warning(s))"));
}

void Sampler::handleProgramChange (const ProgramChangeRequest& r)
{
    if (! validChannel (r.channel)) return;
    const int mapId = instrumentMaps.resolve (engine.channel (r.channel).mapId.load());
    const auto* e = instrumentMaps.find (mapId, r.bank, r.program);
    if (e == nullptr) return;
    const auto key = cacheKeyFor (e->file, e->index);
    if (auto it = mapCache.find (key); it != mapCache.end())
    {
        ++ticket[(size_t) r.channel];
        setChannelInstrument (r.channel, it->second, e->volume);
        return;
    }
    // Load in the background; the old instrument keeps playing until the new one is ready (D-015).
    startLoad (r.channel, e->file, e->index, e->volume, e->mode != LoadMode::onDemand);
}

// ------------------------------------------------------------------------------------------------
// Channels
// ------------------------------------------------------------------------------------------------

Result Sampler::addChannel (int preferredId)
{
    for (int n = -1; n < kMaxChannels; ++n)
    {
        if (n == -1 && (preferredId < 0 || preferredId >= kMaxChannels)) continue;
        const int i = n == -1 ? preferredId : n;
        auto& cs = engine.channel (i);
        if (cs.active.load()) continue;
        cs.instrument.store (nullptr);
        cs.volume.store (1.0f);
        cs.instrumentGain.store (1.0f);
        cs.mute.store (false); cs.solo.store (false);
        cs.midiChannel.store (kMidiChannelOmni);
        cs.outputBus.store (0);
        cs.mapId.store (kMapNone);
        for (auto& s : cs.sends) s.active.store (false);
        status[(size_t) i].store (kStatusNothingLoaded);
        loadErrors[(size_t) i].clear();
        warnings[(size_t) i].clear();
        pendingFile[(size_t) i] = juce::File();
        cs.active.store (true, std::memory_order_release);
        notify (SamplerEvent::Type::channelCount);
        return Result::success (i);
    }
    return Result::error (100, "All 16 sampler channels are in use");
}

Result Sampler::removeChannel (int ch)
{
    if (! validChannel (ch)) return Result::error (101, "Invalid sampler channel");
    auto& cs = engine.channel (ch);
    cs.active.store (false, std::memory_order_release);
    cs.instrument.store (nullptr, std::memory_order_release);
    for (auto& s : cs.sends) s.active.store (false);
    ++ticket[(size_t) ch];
    retire (std::move (instruments[(size_t) ch]));
    instruments[(size_t) ch] = nullptr;
    status[(size_t) ch].store (kStatusNothingLoaded);
    notify (SamplerEvent::Type::channelCount);
    return Result::success();
}

Result Sampler::resetChannel (int ch)
{
    if (! validChannel (ch)) return Result::error (101, "Invalid sampler channel");
    engine.channel (ch).resetRequested.store (true);
    notify (SamplerEvent::Type::channelInfo, ch);
    return Result::success();
}

Result Sampler::reset()
{
    for (int i = 0; i < kMaxChannels; ++i) if (validChannel (i)) engine.channel (i).resetRequested.store (true);
    engine.resetPeakVoices();
    return Result::success();
}

std::vector<int> Sampler::channelIds() const
{
    std::vector<int> v;
    for (int i = 0; i < kMaxChannels; ++i) if (validChannel (i)) v.push_back (i);
    return v;
}

bool Sampler::isChannel (int ch) const { return validChannel (ch); }

ChannelInfo Sampler::getChannelInfo (int ch) const
{
    ChannelInfo info;
    if (! validChannel (ch)) return info;
    auto& cs = const_cast<Engine&> (engine).channel (ch);
    info.id = ch;
    const auto& inst = instruments[(size_t) ch];
    info.instrumentStatus = status[(size_t) ch].load();
    if (inst != nullptr)
    {
        info.instrumentFile = inst->file;
        info.instrumentIndex = inst->index;
        info.instrumentName = inst->info.name;
        if (auto* l = FormatRegistry::instance().loaderFor (inst->file)) info.engineName = l->engineName();
    }
    else if (pendingFile[(size_t) ch] != juce::File())
    {
        info.instrumentFile = pendingFile[(size_t) ch];
        info.instrumentIndex = pendingIndex[(size_t) ch];
    }
    info.loadError = loadErrors[(size_t) ch];
    info.midiChannel = cs.midiChannel.load();
    info.volume = cs.volume.load();
    info.mute = cs.mute.load();
    info.solo = cs.solo.load();
    bool anySolo = false;
    for (int i : channelIds()) if (const_cast<Engine&> (engine).channel (i).solo.load()) anySolo = true;
    info.mutedBySolo = ! info.mute && anySolo && ! info.solo;
    info.outputBus = cs.outputBus.load();
    info.mapSetting = cs.mapId.load();
    info.voices = cs.voiceCount.load();
    info.streams = cs.streamCount.load();
    return info;
}

void Sampler::markLoadFailed (int ch, const juce::File& file, int index, const juce::String& error)
{
    if (! validChannel (ch)) return;
    pendingFile[(size_t) ch] = file;
    pendingIndex[(size_t) ch] = index;
    loadErrors[(size_t) ch] = error;
    status[(size_t) ch].store (-3);
    log (LogLine::Level::error, "Channel " + juce::String (ch + 1) + ": " + error);
    notify (SamplerEvent::Type::channelInfo, ch);
}

InstrumentPtr Sampler::channelInstrument (int ch) const { return (ch >= 0 && ch < kMaxChannels) ? instruments[(size_t) ch] : nullptr; }
juce::StringArray Sampler::channelWarnings (int ch) const { return (ch >= 0 && ch < kMaxChannels) ? warnings[(size_t) ch] : juce::StringArray(); }

#define LINUS_CHECK_CHANNEL(ch) if (! validChannel (ch)) return Result::error (101, "Invalid sampler channel")

Result Sampler::setChannelVolume (int ch, float v)
{
    LINUS_CHECK_CHANNEL (ch);
    engine.channel (ch).volume.store (juce::jlimit (0.0f, 4.0f, v));
    notify (SamplerEvent::Type::channelInfo, ch);
    return Result::success();
}

Result Sampler::setChannelMute (int ch, bool m)
{
    LINUS_CHECK_CHANNEL (ch);
    engine.channel (ch).mute.store (m);
    notify (SamplerEvent::Type::channelInfo, ch);
    return Result::success();
}

Result Sampler::setChannelSolo (int ch, bool s)
{
    LINUS_CHECK_CHANNEL (ch);
    engine.channel (ch).solo.store (s);
    for (int i : channelIds()) notify (SamplerEvent::Type::channelInfo, i);   // MUTED_BY_SOLO changes elsewhere
    return Result::success();
}

Result Sampler::setChannelMidiChannel (int ch, int midiChannel)
{
    LINUS_CHECK_CHANNEL (ch);
    if (midiChannel != kMidiChannelOmni && (midiChannel < 0 || midiChannel > 15)) return Result::error (110, "MIDI channel must be 0..15 or ALL");
    engine.channel (ch).midiChannel.store (midiChannel);
    notify (SamplerEvent::Type::channelInfo, ch);
    return Result::success();
}

Result Sampler::setChannelOutputBus (int ch, int bus)
{
    LINUS_CHECK_CHANNEL (ch);
    if (bus < 0 || bus >= kNumOutputBuses) return Result::error (111, "Output bus must be 0..7");
    engine.channel (ch).outputBus.store (bus);
    notify (SamplerEvent::Type::channelInfo, ch);
    return Result::success();
}

Result Sampler::setChannelMap (int ch, int mapSetting)
{
    LINUS_CHECK_CHANNEL (ch);
    if (mapSetting != kMapNone && mapSetting != kMapDefault && instrumentMaps.get (mapSetting) == nullptr)
        return Result::error (112, "No such MIDI instrument map");
    engine.channel (ch).mapId.store (mapSetting);
    notify (SamplerEvent::Type::channelInfo, ch);
    return Result::success();
}

// ------------------------------------------------------------------------------------------------
// FX sends (F-18)
// ------------------------------------------------------------------------------------------------

Result Sampler::createFxSend (int ch, int controller, const juce::String& name)
{
    LINUS_CHECK_CHANNEL (ch);
    if (controller < 0 || controller > 127) return Result::error (120, "MIDI controller must be 0..127");
    auto& cs = engine.channel (ch);
    for (int s = 0; s < kMaxFxSends; ++s)
    {
        auto& fs = cs.sends[(size_t) s];
        if (fs.active.load()) continue;
        fs.controller.store (controller);
        fs.level.store (0.0f);
        fs.smoothed = 0.0f;
        fs.outputBus.store (-1);
        fs.chain.store (-1);
        fs.chainPosition.store (0);
        sendNames[(size_t) ch][(size_t) s] = name.isNotEmpty() ? name : "Send " + juce::String (s + 1);
        fs.active.store (true, std::memory_order_release);
        notify (SamplerEvent::Type::fxSendCount, ch);
        return Result::success (s);
    }
    return Result::error (121, "This channel already has 4 FX sends");
}

#define LINUS_CHECK_SEND(ch, s) \
    LINUS_CHECK_CHANNEL (ch); \
    if (s < 0 || s >= kMaxFxSends || ! engine.channel (ch).sends[(size_t) s].active.load()) return Result::error (122, "No such FX send")

Result Sampler::destroyFxSend (int ch, int s)
{
    LINUS_CHECK_SEND (ch, s);
    engine.channel (ch).sends[(size_t) s].active.store (false);
    notify (SamplerEvent::Type::fxSendCount, ch);
    return Result::success();
}

std::vector<int> Sampler::fxSendIds (int ch) const
{
    std::vector<int> v;
    if (! validChannel (ch)) return v;
    for (int s = 0; s < kMaxFxSends; ++s)
        if (const_cast<Engine&> (engine).channel (ch).sends[(size_t) s].active.load()) v.push_back (s);
    return v;
}

FxSendInfo Sampler::getFxSendInfo (int ch, int s) const
{
    FxSendInfo i;
    if (! validChannel (ch) || s < 0 || s >= kMaxFxSends) return i;
    auto& fs = const_cast<Engine&> (engine).channel (ch).sends[(size_t) s];
    if (! fs.active.load()) return i;
    i.id = s;
    i.name = sendNames[(size_t) ch][(size_t) s];
    i.controller = fs.controller.load();
    i.level = fs.level.load();
    i.outputBus = fs.outputBus.load();
    i.chain = fs.chain.load();
    i.chainPosition = fs.chainPosition.load();
    return i;
}

Result Sampler::setFxSendName (int ch, int s, const juce::String& name)
{
    LINUS_CHECK_SEND (ch, s);
    sendNames[(size_t) ch][(size_t) s] = name;
    notify (SamplerEvent::Type::fxSendInfo, ch, s);
    return Result::success();
}

Result Sampler::setFxSendLevel (int ch, int s, float level)
{
    LINUS_CHECK_SEND (ch, s);
    engine.channel (ch).sends[(size_t) s].level.store (juce::jlimit (0.0f, 4.0f, level));
    notify (SamplerEvent::Type::fxSendInfo, ch, s);
    return Result::success();
}

Result Sampler::setFxSendController (int ch, int s, int controller)
{
    LINUS_CHECK_SEND (ch, s);
    if (controller < 0 || controller > 127) return Result::error (120, "MIDI controller must be 0..127");
    engine.channel (ch).sends[(size_t) s].controller.store (controller);
    notify (SamplerEvent::Type::fxSendInfo, ch, s);
    return Result::success();
}

Result Sampler::setFxSendOutputBus (int ch, int s, int bus)
{
    LINUS_CHECK_SEND (ch, s);
    if (bus < -1 || bus >= kNumOutputBuses) return Result::error (111, "Output bus must be -1..7");
    engine.channel (ch).sends[(size_t) s].outputBus.store (bus);
    notify (SamplerEvent::Type::fxSendInfo, ch, s);
    return Result::success();
}

Result Sampler::setFxSendEffect (int ch, int s, int chain, int position)
{
    LINUS_CHECK_SEND (ch, s);
    if (chain < 0 || chain >= kMaxChains || ! engine.chain (chain).active.load()) return Result::error (130, "No such send effect chain");
    if (position < 0 || position >= kMaxChainSlots) return Result::error (131, "Chain position out of range");
    auto& fs = engine.channel (ch).sends[(size_t) s];
    fs.chainPosition.store (position);
    fs.chain.store (chain);
    notify (SamplerEvent::Type::fxSendInfo, ch, s);
    return Result::success();
}

Result Sampler::removeFxSendEffect (int ch, int s)
{
    LINUS_CHECK_SEND (ch, s);
    engine.channel (ch).sends[(size_t) s].chain.store (-1);   // signal goes straight to its bus (F-18)
    notify (SamplerEvent::Type::fxSendInfo, ch, s);
    return Result::success();
}

// ------------------------------------------------------------------------------------------------
// Effects + chains (F-19)
// ------------------------------------------------------------------------------------------------

Result Sampler::createEffect (const juce::String& type)
{
    const int id = nextEffectId;
    auto fx = EffectFactory::create (type, id);
    if (fx == nullptr) return Result::error (140, ("Unknown effect: " + type).toRawUTF8());
    ++nextEffectId;
    fx->prepare (sampleRate, kMaxSubBlock);
    effects[id] = std::move (fx);
    notify (SamplerEvent::Type::effectInstanceCount);
    return Result::success (id);
}

Result Sampler::destroyEffect (int id)
{
    auto it = effects.find (id);
    if (it == effects.end()) return Result::error (141, "No such effect instance");
    if (it->second->inUse.load()) return Result::error (142, "Effect instance is in use by a send effect chain");
    // The audio thread may have used it in the block that is running now: delete it later.
    graveyard.push_back ({ nullptr, std::move (it->second), juce::Time::getMillisecondCounterHiRes() * 0.001 });
    effects.erase (it);
    notify (SamplerEvent::Type::effectInstanceCount);
    return Result::success();
}

std::vector<int> Sampler::effectIds() const
{
    std::vector<int> v;
    for (auto& [id, fx] : effects) v.push_back (id);
    return v;
}

EffectInstance* Sampler::getEffect (int id) const
{
    auto it = effects.find (id);
    return it == effects.end() ? nullptr : it->second.get();
}

Result Sampler::setEffectParam (int id, int param, float value)
{
    auto* fx = getEffect (id);
    if (fx == nullptr) return Result::error (141, "No such effect instance");
    if (param < 0 || param >= fx->numParams()) return Result::error (143, "No such input control");
    fx->param (param).set (value);
    notify (SamplerEvent::Type::effectInstanceInfo, id);
    return Result::success();
}

Result Sampler::addChain (int bus)
{
    for (int c = 0; c < kMaxChains; ++c)
    {
        auto& ch = engine.chain (c);
        if (ch.active.load()) continue;
        for (auto& s : ch.slots) s.store (nullptr);
        ch.outputBus.store (juce::jlimit (0, kNumOutputBuses - 1, bus));
        ch.active.store (true, std::memory_order_release);
        notify (SamplerEvent::Type::chainCount);
        return Result::success (c);
    }
    return Result::error (132, "All 4 send effect chains are in use");
}

#define LINUS_CHECK_CHAIN(c) if (c < 0 || c >= kMaxChains || ! engine.chain (c).active.load()) return Result::error (130, "No such send effect chain")

Result Sampler::removeChain (int c)
{
    LINUS_CHECK_CHAIN (c);
    auto& chn = engine.chain (c);
    chn.active.store (false, std::memory_order_release);
    for (auto& s : chn.slots)
        if (auto* fx = s.exchange (nullptr)) fx->inUse.store (false);
    for (int i : channelIds())
        for (auto& fs : engine.channel (i).sends)
            if (fs.chain.load() == c) fs.chain.store (-1);
    notify (SamplerEvent::Type::chainCount);
    return Result::success();
}

std::vector<int> Sampler::chainIds() const
{
    std::vector<int> v;
    for (int c = 0; c < kMaxChains; ++c) if (const_cast<Engine&> (engine).chain (c).active.load()) v.push_back (c);
    return v;
}

Result Sampler::insertChainEffect (int c, int position, int id)
{
    LINUS_CHECK_CHAIN (c);
    auto* fx = getEffect (id);
    if (fx == nullptr) return Result::error (141, "No such effect instance");
    if (fx->inUse.load()) return Result::error (142, "Effect instance is already used in a chain");
    auto& chn = engine.chain (c);
    if (position < 0 || position >= kMaxChainSlots) return Result::error (131, "Chain position out of range");
    // Shift later effects up by one if the slot is taken (like LSCP INSERT).
    if (chn.slots[(size_t) position].load() != nullptr)
    {
        if (chn.slots[(size_t) (kMaxChainSlots - 1)].load() != nullptr) return Result::error (133, "Chain is full");
        for (int p = kMaxChainSlots - 1; p > position; --p)
            chn.slots[(size_t) p].store (chn.slots[(size_t) (p - 1)].load(), std::memory_order_release);
    }
    fx->reset();
    fx->inUse.store (true);
    chn.slots[(size_t) position].store (fx, std::memory_order_release);
    notify (SamplerEvent::Type::chainInfo, c);
    return Result::success (position);
}

Result Sampler::appendChainEffect (int c, int id)
{
    LINUS_CHECK_CHAIN (c);
    auto& chn = engine.chain (c);
    int pos = 0;
    for (int p = 0; p < kMaxChainSlots; ++p) if (chn.slots[(size_t) p].load() != nullptr) pos = p + 1;
    if (pos >= kMaxChainSlots) return Result::error (133, "Chain is full");
    return insertChainEffect (c, pos, id);
}

Result Sampler::removeChainEffect (int c, int position)
{
    LINUS_CHECK_CHAIN (c);
    if (position < 0 || position >= kMaxChainSlots) return Result::error (131, "Chain position out of range");
    auto& chn = engine.chain (c);
    auto* fx = chn.slots[(size_t) position].exchange (nullptr, std::memory_order_acq_rel);
    if (fx == nullptr) return Result::error (134, "No effect at this chain position");
    // Keep the chain compact.
    for (int p = position; p < kMaxChainSlots - 1; ++p)
        chn.slots[(size_t) p].store (chn.slots[(size_t) (p + 1)].load(), std::memory_order_release);
    chn.slots[(size_t) (kMaxChainSlots - 1)].store (nullptr);
    // The instance itself is only destroyed via destroyEffect, which defers the delete (graveyard).
    fx->inUse.store (false);
    notify (SamplerEvent::Type::chainInfo, c);
    return Result::success();
}

Result Sampler::setChainOutputBus (int c, int bus)
{
    LINUS_CHECK_CHAIN (c);
    engine.chain (c).outputBus.store (juce::jlimit (0, kNumOutputBuses - 1, bus));
    notify (SamplerEvent::Type::chainInfo, c);
    return Result::success();
}

std::vector<int> Sampler::chainEffects (int c) const
{
    std::vector<int> v;
    if (c < 0 || c >= kMaxChains) return v;
    for (auto& s : const_cast<Engine&> (engine).chain (c).slots)
    {
        auto* fx = s.load();
        v.push_back (fx != nullptr ? fx->getId() : -1);
    }
    return v;
}

int Sampler::chainOutputBus (int c) const { return (c >= 0 && c < kMaxChains) ? const_cast<Engine&> (engine).chain (c).outputBus.load() : 0; }

// ------------------------------------------------------------------------------------------------
// Global
// ------------------------------------------------------------------------------------------------

Result Sampler::setGlobalVolume (float v)
{
    engine.globalVolume.store (juce::jlimit (0.0f, 4.0f, v));
    notify (SamplerEvent::Type::globalInfo);
    return Result::success();
}

Result Sampler::setVoiceLimit (int v)
{
    if (v < 1) return Result::error (150, "Voice limit must be > 0");
    engine.voiceLimit.store (juce::jmin (v, kMaxVoiceLimit));
    notify (SamplerEvent::Type::globalInfo);
    return v > kMaxVoiceLimit ? Result::warning (151, "Voice limit capped at 256") : Result::success();
}

Result Sampler::setStreamLimit (int s)
{
    if (s < 0) return Result::error (152, "Stream limit must be >= 0");
    engine.streamLimit.store (juce::jmin (s, kStreamPoolSize));
    notify (SamplerEvent::Type::globalInfo);
    return s > kStreamPoolSize ? Result::warning (153, "Stream limit capped at 256") : Result::success();
}

// ------------------------------------------------------------------------------------------------
// Maps
// ------------------------------------------------------------------------------------------------

Result Sampler::addMap (const juce::String& name)
{
    const int id = instrumentMaps.addMap (name);
    notify (SamplerEvent::Type::mapCount);
    return Result::success (id);
}

Result Sampler::removeMap (int id)
{
    if (! instrumentMaps.removeMap (id)) return Result::error (160, "No such MIDI instrument map");
    for (int i : channelIds())
        if (engine.channel (i).mapId.load() == id) engine.channel (i).mapId.store (kMapNone);   // F-20: fall back to NONE
    notify (SamplerEvent::Type::mapCount);
    return Result::success();
}

Result Sampler::mapInstrument (int map, int bank, int program, const MapEntry& entry)
{
    if (! instrumentMaps.map (map, bank, program, entry)) return Result::error (161, "Invalid map, bank or program");
    if (entry.mode == LoadMode::persistent && ! mapCache.count (cacheKeyFor (entry.file, entry.index)))
        startLoad (-1, entry.file, entry.index, entry.volume, true);   // PERSISTENT loads right away
    notify (SamplerEvent::Type::mapInfo, map);
    return Result::success();
}

Result Sampler::unmapInstrument (int map, int bank, int program)
{
    if (! instrumentMaps.unmap (map, bank, program)) return Result::error (162, "No such map entry");
    notify (SamplerEvent::Type::mapInfo, map);
    return Result::success();
}

int Sampler::cachedMapInstrumentCount() const { return (int) mapCache.size(); }

// ------------------------------------------------------------------------------------------------

void Sampler::clearAll()
{
    for (int i : channelIds()) removeChannel (i);
    for (int c : chainIds()) removeChain (c);
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    for (auto& [id, fx] : effects) graveyard.push_back ({ nullptr, std::move (fx), now });
    effects.clear();
    nextEffectId = 0;
    instrumentMaps.removeAll();
    mapCache.clear();
    engine.masterEq.resetToDefaults();   // master section back to flat
    notify (SamplerEvent::Type::mapCount);
    notify (SamplerEvent::Type::effectInstanceCount);
    notify (SamplerEvent::Type::globalInfo);
}

} // namespace linus
