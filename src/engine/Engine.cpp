#include "engine/Engine.h"

namespace linus
{

Engine::Engine()
{
    channelBuf.clear();
    busBuf.clear();
    chainIn.clear();
    chainWork.clear();
}

Engine::~Engine()
{
    diskStreamer.stop();
}

void Engine::prepare (double sr, int)
{
    sampleRate = sr > 0 ? sr : 44100.0;
    for (auto& v : voices) freeVoice (v);
    masterEq.prepare (sampleRate);
    diskStreamer.start();
}

void Engine::release()
{
    for (auto& v : voices) freeVoice (v);
}

// ------------------------------------------------------------------------------------------------
// Audio thread
// ------------------------------------------------------------------------------------------------

void Engine::process (std::array<std::array<float*, 2>, kNumOutputBuses>& outputs, int numSamples, const juce::MidiBuffer& midi) noexcept
{
    const auto t0 = juce::Time::getHighResolutionTicks();

    // Pick up instrument swaps, resets and removed channels (KI-1: voices fade, nothing allocates).
    for (int i = 0; i < kMaxChannels; ++i)
    {
        auto& ch = channels[(size_t) i];
        if (ch.resetRequested.exchange (false))
        {
            killChannelVoices (i, true);
            ch.sustainPedal = false; ch.pitchBendCents = 0.0f; ch.bankMsb = ch.bankLsb = 0;
            ch.keyDown.fill (false); ch.roundRobin.fill (0);
            ch.heldKeys[0].store (0); ch.heldKeys[1].store (0);
            for (auto& s : ch.sends) s.smoothed = s.level.load();
        }
        const Instrument* inst = ch.active.load (std::memory_order_acquire) ? ch.instrument.load (std::memory_order_acquire) : nullptr;
        if (inst != ch.seen)
        {
            killChannelVoices (i, true);
            ch.seen = inst;
            ch.keyswitch = inst != nullptr ? inst->swDefault : -1;
            ch.lastKeyswitch.store (ch.keyswitch);
        }
    }

    auto it = midi.begin();
    const auto end = midi.end();

    for (int offset = 0; offset < numSamples; offset += kMaxSubBlock)
    {
        const int num = juce::jmin (kMaxSubBlock, numSamples - offset);
        for (int c = 0; c < channelBuf.getNumChannels(); ++c) juce::FloatVectorOperations::clear (channelBuf.getWritePointer (c), num);
        for (int c = 0; c < chainIn.getNumChannels(); ++c)    juce::FloatVectorOperations::clear (chainIn.getWritePointer (c), num);

        int cursor = 0;
        for (; it != end; ++it)
        {
            const auto meta = *it;
            const int pos = meta.samplePosition - offset;
            if (pos >= num) break;
            const int at = juce::jlimit (0, num, pos);
            if (at > cursor) { renderSegment (cursor, at - cursor); cursor = at; }
            handleMidi (meta.getMessage());
        }
        if (cursor < num) renderSegment (cursor, num - cursor);

        mixAndRoute (outputs, offset, num);
    }

    // Telemetry
    int total = 0, streams = 0;
    std::array<int, kMaxChannels> perChannel {}, perChannelStreams {};
    for (auto& v : voices)
        if (v.countsTowardLimit() && v.channel >= 0)
        {
            ++total; ++perChannel[(size_t) v.channel];
            if (v.streamSlot >= 0) { ++streams; ++perChannelStreams[(size_t) v.channel]; }
        }
    for (int i = 0; i < kMaxChannels; ++i)
    {
        channels[(size_t) i].voiceCount.store (perChannel[(size_t) i], std::memory_order_relaxed);
        channels[(size_t) i].streamCount.store (perChannelStreams[(size_t) i], std::memory_order_relaxed);
    }
    totalVoices.store (total, std::memory_order_relaxed);
    totalStreams.store (streams, std::memory_order_relaxed);
    if (total > peakVoices.load (std::memory_order_relaxed)) peakVoices.store (total, std::memory_order_relaxed);

    const double elapsed = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0);
    const double budget = numSamples / sampleRate;
    const float load = budget > 0 ? (float) (elapsed / budget) : 0.0f;
    cpuLoad.store (cpuLoad.load (std::memory_order_relaxed) * 0.9f + load * 0.1f, std::memory_order_relaxed);
}

void Engine::renderSegment (int start, int num) noexcept
{
    for (auto& v : voices)
        if (v.isActive())
            renderVoice (v, channelBuf.getWritePointer (v.channel * 2) + start,
                            channelBuf.getWritePointer (v.channel * 2 + 1) + start, num);
}

float Engine::fetch (Voice& v, juce::int64 frame, int c) noexcept
{
    if (frame < 0) return 0.0f;
    if (v.looping && frame > v.loopEnd) frame -= (v.loopEnd - v.loopStart + 1);
    const SampleData& s = *v.sample;
    if (frame >= s.totalFrames) return 0.0f;
    const int sc = juce::jmin (c, s.numChannels - 1);
    if (frame < s.preloadFrames)
        return s.ram.getSample (sc, (int) frame);

    if (v.streamSlot < 0) { v.underrun = true; return 0.0f; }
    auto& st = diskStreamer.slot (v.streamSlot);
    if (frame >= st.written.load (std::memory_order_acquire)) { v.underrun = true; return 0.0f; }
    return st.ring[sc][frame & DiskStream::kRingMask];
}

void Engine::renderVoice (Voice& v, float* outL, float* outR, int num) noexcept
{
    const auto& ch = channels[(size_t) v.channel];
    const double inc = v.baseIncrement * std::exp2 (ch.pitchBendCents / 1200.0);

    // KI-2: if the data this block (plus a fade) needs isn't there yet, start fading now, while it still is.
    if (v.sample->streamed && ! v.looping && v.state != Voice::State::fading)
    {
        const juce::int64 available = v.streamSlot >= 0
            ? diskStreamer.slot (v.streamSlot).written.load (std::memory_order_acquire)
            : (juce::int64) v.sample->preloadFrames;
        if (available < v.endFrame)
        {
            const double fadeSeconds = 0.003;
            const double needed = (num + fadeSeconds * sampleRate) * inc + 8.0;
            if (v.pos + needed > (double) available)
            {
                if (v.streamSlot >= 0) diskStreamer.underruns.fetch_add (1, std::memory_order_relaxed);
                fadeVoice (v, (float) fadeSeconds);
            }
        }
    }
    const bool cubic = cubicInterpolation.load (std::memory_order_relaxed);
    const bool stereo = v.sample->numChannels > 1;
    const bool filtered = v.filter.type != FilterType::none;

    for (int i = 0; i < num; ++i)
    {
        const float e = v.env.next();
        if (v.env.stage == Envelope::idle) { freeVoice (v); return; }

        const auto frame = (juce::int64) v.pos;
        if (! v.looping && frame >= v.endFrame) { freeVoice (v); return; }
        const float frac = (float) (v.pos - (double) frame);

        float s[2];
        for (int c = 0; c < (stereo ? 2 : 1); ++c)
        {
            if (cubic)
            {
                const float xm1 = fetch (v, frame - 1, c), x0 = fetch (v, frame, c);
                const float x1 = fetch (v, frame + 1, c), x2 = fetch (v, frame + 2, c);
                // 4-point, 3rd-order Hermite
                const float c1 = 0.5f * (x1 - xm1);
                const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
                const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
                s[c] = ((c3 * frac + c2) * frac + c1) * frac + x0;
            }
            else
            {
                const float x0 = fetch (v, frame, c), x1 = fetch (v, frame + 1, c);
                s[c] = x0 + (x1 - x0) * frac;
            }
        }
        if (! stereo) s[1] = s[0];

        if (filtered) { s[0] = v.filter.process (s[0], 0); s[1] = v.filter.process (s[1], 1); }

        const float g = e * v.fadeGain;
        outL[i] += s[0] * g * v.gainL;
        outR[i] += s[1] * g * v.gainR;

        v.pos += inc;
        if (v.looping && v.pos >= (double) (v.loopEnd + 1))
            v.pos -= (double) (v.loopEnd + 1 - v.loopStart);

        if (v.state == Voice::State::fading)
        {
            v.fadeGain -= v.fadeStep;
            if (v.fadeGain <= 0.0f) { freeVoice (v); return; }
        }

        if (v.underrun && v.state != Voice::State::fading)
        {
            // KI-2: out of data -> fade out quickly instead of clicking.
            diskStreamer.underruns.fetch_add (1, std::memory_order_relaxed);
            fadeVoice (v, 0.003f);
        }
    }

    if (v.streamSlot >= 0)
    {
        const auto keep = juce::jmax (v.sample->preloadFrames > 0 ? (juce::int64) v.sample->preloadFrames : 0, (juce::int64) v.pos - 4);
        diskStreamer.slot (v.streamSlot).consumed.store (keep, std::memory_order_release);
    }
}

void Engine::handleMidi (const juce::MidiMessage& m) noexcept
{
    const int midiCh = m.getChannel() - 1;   // 0..15, -1 for sysex etc.
    if (midiCh < 0) return;

    for (int i = 0; i < kMaxChannels; ++i)
    {
        auto& ch = channels[(size_t) i];
        if (! ch.active.load (std::memory_order_relaxed)) continue;
        const int want = ch.midiChannel.load (std::memory_order_relaxed);
        if (want != kMidiChannelOmni && want != midiCh) continue;

        ch.midiActivity.fetch_add (1, std::memory_order_relaxed);

        if (m.isNoteOn())
            noteOn (ch, i, m.getNoteNumber(), m.getVelocity());
        else if (m.isNoteOff())
            noteOff (ch, i, m.getNoteNumber());
        else if (m.isController())
        {
            const int cc = m.getControllerNumber(), val = m.getControllerValue();
            for (auto& s : ch.sends)
                if (s.active.load (std::memory_order_relaxed) && s.controller.load (std::memory_order_relaxed) == cc)
                    s.level.store ((float) val / 127.0f, std::memory_order_relaxed);   // F-18

            if (cc == 64)
            {
                ch.sustainPedal = val >= 64;
                if (! ch.sustainPedal)
                    for (auto& v : voices)
                        if (v.channel == i && v.sustained && v.state == Voice::State::playing) { v.sustained = false; releaseVoice (v); }
            }
            else if (cc == 0)   ch.bankMsb = val;
            else if (cc == 32)  ch.bankLsb = val;
            else if (cc == 120) killChannelVoices (i, true);
            else if (cc == 123)
            {
                for (auto& v : voices) if (v.channel == i && v.state == Voice::State::playing) releaseVoice (v);
            }
            else if (cc == 121) { ch.pitchBendCents = 0.0f; ch.sustainPedal = false; }
        }
        else if (m.isPitchWheel())
            ch.pitchBendCents = (float) (m.getPitchWheelValue() - 8192) / 8192.0f * (float) pitchBendRange.load() * 100.0f;
        else if (m.isProgramChange())
        {
            if (ch.mapId.load (std::memory_order_relaxed) != kMapNone)
            {
                int s1, n1, s2, n2;
                programFifo.prepareToWrite (1, s1, n1, s2, n2);
                if (n1 > 0)
                {
                    programRequests[(size_t) s1] = { i, ch.bankMsb * 128 + ch.bankLsb, m.getProgramChangeNumber() };
                    programFifo.finishedWrite (1);
                }
            }
        }
    }
}

void Engine::noteOn (ChannelState& ch, int chIdx, int key, int vel) noexcept
{
    ch.heldKeys[key / 64].fetch_or ((juce::uint64) 1 << (key % 64), std::memory_order_relaxed);
    const Instrument* inst = ch.seen;
    if (inst == nullptr) return;

    if (inst->swLoKey >= 0 && key >= inst->swLoKey && key <= inst->swHiKey)
    {
        ch.keyswitch = key;
        ch.lastKeyswitch.store (key, std::memory_order_relaxed);
        return;
    }

    ch.keyDown[(size_t) key] = true;
    ch.noteVelocity[(size_t) key] = (juce::uint8) vel;
    const auto rr = ch.roundRobin[(size_t) key]++;
    const float rnd = rng.nextFloat();
    const int sw = ch.keyswitch >= 0 ? ch.keyswitch : inst->swDefault;
    eventStartStamp = stampCounter + 1;

    for (auto& r : inst->regions)
    {
        if (r.trigger != Trigger::attack || ! r.matches (key, vel)) continue;
        if (r.swLast >= 0 && r.swLast != sw) continue;
        if (r.seqLength > 1 && (int) (rr % (juce::uint32) r.seqLength) + 1 != r.seqPosition) continue;
        if (rnd < r.loRand || rnd >= r.hiRand) continue;
        startVoice (chIdx, ch, *inst, r, key, vel, false);
    }
}

void Engine::noteOff (ChannelState& ch, int chIdx, int key) noexcept
{
    ch.heldKeys[key / 64].fetch_and (~((juce::uint64) 1 << (key % 64)), std::memory_order_relaxed);
    const Instrument* inst = ch.seen;
    if (inst == nullptr) return;
    if (inst->swLoKey >= 0 && key >= inst->swLoKey && key <= inst->swHiKey) return;

    ch.keyDown[(size_t) key] = false;
    for (auto& v : voices)
        if (v.channel == chIdx && v.note == key && v.state == Voice::State::playing && ! v.isReleaseTrigger)
        {
            if (ch.sustainPedal) v.sustained = true;
            else releaseVoice (v);
        }

    const int vel = juce::jmax (1, (int) ch.noteVelocity[(size_t) key]);
    eventStartStamp = stampCounter + 1;
    const int sw = ch.keyswitch >= 0 ? ch.keyswitch : inst->swDefault;
    for (auto& r : inst->regions)
        if (r.trigger == Trigger::release && r.matches (key, vel) && (r.swLast < 0 || r.swLast == sw))
            startVoice (chIdx, ch, *inst, r, key, vel, true);
}

void Engine::startVoice (int chIdx, ChannelState& ch, const Instrument& inst, const Region& r, int key, int vel, bool releaseTrigger) noexcept
{
    if (r.sample == nullptr) return;
    const SampleData& s = *r.sample;

    // Exclusive groups: a new voice in group G silences voices with off_by == G.
    if (r.group != 0)
        for (auto& v : voices)
            if (v.channel == chIdx && v.countsTowardLimit() && v.startStamp < eventStartStamp && v.region != nullptr && v.region->offBy == r.group)
                fadeVoice (v, 0.006f);

    // Voice limit (F-08, D-008): steal oldest released voice, then oldest on this channel, then oldest overall.
    const int limit = juce::jlimit (1, kMaxVoiceLimit, voiceLimit.load (std::memory_order_relaxed));
    int count = 0;
    for (auto& v : voices) if (v.countsTowardLimit()) ++count;
    while (count >= limit)
    {
        Voice* victim = nullptr;
        for (auto& v : voices)
            if (v.state == Voice::State::released && (victim == nullptr || v.startStamp < victim->startStamp)) victim = &v;
        if (victim == nullptr)
            for (auto& v : voices)
                if (v.state == Voice::State::playing && v.channel == chIdx && (victim == nullptr || v.startStamp < victim->startStamp)) victim = &v;
        if (victim == nullptr)
            for (auto& v : voices)
                if (v.countsTowardLimit() && (victim == nullptr || v.startStamp < victim->startStamp)) victim = &v;
        if (victim == nullptr) break;
        fadeVoice (*victim);
        voicesStolen.fetch_add (1, std::memory_order_relaxed);
        --count;
    }

    Voice* vp = allocateVoice (chIdx);
    if (vp == nullptr) return;
    Voice& v = *vp;

    v.channel = chIdx;
    v.note = key;
    v.velocity = vel;
    v.startStamp = ++stampCounter;
    v.region = &r;
    v.instrument = &inst;
    v.sample = &s;
    v.isReleaseTrigger = releaseTrigger;
    v.sustained = false;
    v.underrun = false;
    v.fadeGain = 1.0f; v.fadeStep = 0.0f;

    const double cents = (key - r.pitchKeycenter) * (double) r.pitchKeytrack + r.tuneCents;
    v.baseIncrement = (s.sampleRate / sampleRate) * std::exp2 (cents / 1200.0);

    const float velNorm = (float) vel / 127.0f;
    const float velGain = 1.0f - (r.ampVeltrack / 100.0f) * (1.0f - velNorm * velNorm);
    const float gain = juce::Decibels::decibelsToGain (r.volumeDb, -144.0f) * juce::jmax (0.0f, velGain);
    const float p = juce::jlimit (-1.0f, 1.0f, r.pan / 100.0f);
    if (s.numChannels > 1)
    {
        v.gainL = gain * (p > 0.0f ? 1.0f - p : 1.0f);
        v.gainR = gain * (p < 0.0f ? 1.0f + p : 1.0f);
    }
    else
    {
        const float angle = (p + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
        v.gainL = gain * std::cos (angle) * juce::MathConstants<float>::sqrt2;
        v.gainR = gain * std::sin (angle) * juce::MathConstants<float>::sqrt2;
    }

    v.pos = (double) juce::jlimit ((juce::int64) 0, juce::jmax ((juce::int64) 0, s.totalFrames - 1), r.offset);
    v.endFrame = (r.end >= 0) ? juce::jmin (r.end + 1, s.totalFrames) : s.totalFrames;

    juce::int64 ls = r.loopStart, le = r.loopEnd;
    if (ls < 0 || le <= ls) { ls = s.fileLoopStart; le = s.fileLoopEnd; }
    v.loopStart = ls; v.loopEnd = juce::jmin (le, s.totalFrames - 1);
    v.looping = (r.loopMode == LoopMode::continuous || r.loopMode == LoopMode::sustain)
                && v.loopStart >= 0 && v.loopEnd > v.loopStart && ! s.streamed;

    v.env.start (r, sampleRate);
    v.filter.setup (r.filterType, r.cutoffHz, r.resonanceDb, sampleRate);

    v.streamSlot = -1;
    if (s.streamed)
    {
        int active = 0;
        for (auto& o : voices) if (o.streamSlot >= 0) ++active;
        if (active < juce::jlimit (0, kStreamPoolSize, streamLimit.load (std::memory_order_relaxed)))
            v.streamSlot = diskStreamer.claim (&s, s.preloadFrames, s.totalFrames);
        if (v.streamSlot < 0)
            streamLimitHits.fetch_add (1, std::memory_order_relaxed);   // plays the RAM head, then fades
    }

    v.state = Voice::State::playing;
    if (r.loopMode == LoopMode::oneShot) v.isReleaseTrigger = true;    // one-shots ignore note-off
    juce::ignoreUnused (ch);
}

Voice* Engine::allocateVoice (int) noexcept
{
    for (auto& v : voices) if (v.state == Voice::State::free) return &v;
    // Pool exhausted (many voices still fading): reuse the oldest fading voice, then the oldest voice.
    Voice* victim = nullptr;
    for (auto& v : voices)
        if (v.state == Voice::State::fading && (victim == nullptr || v.startStamp < victim->startStamp)) victim = &v;
    if (victim == nullptr)
        for (auto& v : voices)
            if (victim == nullptr || v.startStamp < victim->startStamp) victim = &v;
    if (victim != nullptr) freeVoice (*victim);
    return victim;
}

void Engine::releaseVoice (Voice& v) noexcept
{
    if (v.state != Voice::State::playing) return;
    if (v.region != nullptr && v.region->loopMode == LoopMode::oneShot) return;
    v.state = Voice::State::released;
    if (v.region != nullptr && v.region->loopMode == LoopMode::sustain) v.looping = false;
    v.env.noteOff();
}

void Engine::fadeVoice (Voice& v, float seconds) noexcept
{
    if (v.state == Voice::State::free || v.state == Voice::State::fading) return;
    v.state = Voice::State::fading;
    v.fadeStep = 1.0f / (float) juce::jmax (1.0, seconds * sampleRate);
}

void Engine::freeVoice (Voice& v) noexcept
{
    if (v.streamSlot >= 0) diskStreamer.close (v.streamSlot);
    v.streamSlot = -1;
    v.state = Voice::State::free;
    v.channel = -1; v.note = -1;
    v.region = nullptr; v.instrument = nullptr; v.sample = nullptr;
    v.env.stage = Envelope::idle;
}

void Engine::killChannelVoices (int chIdx, bool fade) noexcept
{
    for (auto& v : voices)
        if (v.isActive() && v.channel == chIdx)
        {
            if (fade) fadeVoice (v); else freeVoice (v);
        }
}

void Engine::mixAndRoute (std::array<std::array<float*, 2>, kNumOutputBuses>& outputs, int offset, int num) noexcept
{
    for (int c = 0; c < busBuf.getNumChannels(); ++c) juce::FloatVectorOperations::clear (busBuf.getWritePointer (c), num);

    int lastAux = 0;
    for (int b = kNumOutputBuses - 1; b >= 1; --b) if (outputs[(size_t) b][0] != nullptr) { lastAux = b; break; }
    auto busOrMain = [&outputs] (int b) { return (b >= 0 && b < kNumOutputBuses && outputs[(size_t) b][0] != nullptr) ? b : 0; };

    bool anySolo = false;
    for (auto& ch : channels) if (ch.active.load (std::memory_order_relaxed) && ch.solo.load (std::memory_order_relaxed)) anySolo = true;

    for (int i = 0; i < kMaxChannels; ++i)
    {
        auto& ch = channels[(size_t) i];
        if (! ch.active.load (std::memory_order_relaxed)) { ch.peak.store (0.0f, std::memory_order_relaxed); continue; }
        const float* L = channelBuf.getReadPointer (i * 2);
        const float* R = channelBuf.getReadPointer (i * 2 + 1);
        const float gain = ch.volume.load (std::memory_order_relaxed) * ch.instrumentGain.load (std::memory_order_relaxed);
        const bool muted = ch.mute.load (std::memory_order_relaxed) || (anySolo && ! ch.solo.load (std::memory_order_relaxed));

        const float pk = juce::jmax (juce::FloatVectorOperations::findMaximum (L, num), -juce::FloatVectorOperations::findMinimum (L, num),
                                     juce::FloatVectorOperations::findMaximum (R, num), -juce::FloatVectorOperations::findMinimum (R, num)) * (muted ? 0.0f : gain);
        ch.peak.store (juce::jmax (pk, ch.peak.load (std::memory_order_relaxed) * 0.94f), std::memory_order_relaxed);
        if (muted) continue;

        const int bus = busOrMain (ch.outputBus.load (std::memory_order_relaxed));
        busBuf.addFrom (bus * 2, 0, L, num, gain);
        busBuf.addFrom (bus * 2 + 1, 0, R, num, gain);

        // FX sends, post-fader (F-18, D-012)
        for (auto& s : ch.sends)
        {
            if (! s.active.load (std::memory_order_relaxed)) continue;
            const float target = s.level.load (std::memory_order_relaxed);
            if (target <= 0.0f && s.smoothed <= 0.0f) continue;
            float *dl, *dr;
            const int c = s.chain.load (std::memory_order_relaxed);
            if (c >= 0 && c < kMaxChains && chains[(size_t) c].active.load (std::memory_order_relaxed))
            {
                const int pos = juce::jlimit (0, kMaxChainSlots - 1, s.chainPosition.load (std::memory_order_relaxed));
                const int base = (c * kMaxChainSlots + pos) * 2;
                dl = chainIn.getWritePointer (base); dr = chainIn.getWritePointer (base + 1);
            }
            else
            {
                const int ob = s.outputBus.load (std::memory_order_relaxed);
                const int b = ob < 0 ? lastAux : busOrMain (ob);
                dl = busBuf.getWritePointer (b * 2); dr = busBuf.getWritePointer (b * 2 + 1);
            }
            // Linear ramp over the block avoids zipper noise when the CC moves.
            const float step = (target - s.smoothed) / (float) num;
            float lv = s.smoothed;
            for (int j = 0; j < num; ++j)
            {
                lv += step;
                dl[j] += L[j] * lv * gain;
                dr[j] += R[j] * lv * gain;
            }
            s.smoothed = target;
        }
    }

    // Send effect chains (F-19)
    const double bpm = hostBpm.load (std::memory_order_relaxed);
    for (int c = 0; c < kMaxChains; ++c)
    {
        auto& chn = chains[(size_t) c];
        if (! chn.active.load (std::memory_order_relaxed)) continue;
        float* wl = chainWork.getWritePointer (0);
        float* wr = chainWork.getWritePointer (1);
        juce::FloatVectorOperations::clear (wl, num);
        juce::FloatVectorOperations::clear (wr, num);
        for (int pos = 0; pos < kMaxChainSlots; ++pos)
        {
            const int base = (c * kMaxChainSlots + pos) * 2;
            juce::FloatVectorOperations::add (wl, chainIn.getReadPointer (base), num);
            juce::FloatVectorOperations::add (wr, chainIn.getReadPointer (base + 1), num);
            if (auto* fx = chn.slots[(size_t) pos].load (std::memory_order_acquire))
                if (! fx->bypass.load (std::memory_order_relaxed))
                {
                    fx->setTempo (bpm);
                    fx->process (wl, wr, num);
                }
        }
        const int b = busOrMain (chn.outputBus.load (std::memory_order_relaxed));
        busBuf.addFrom (b * 2, 0, wl, num);
        busBuf.addFrom (b * 2 + 1, 0, wr, num);
    }

    // Master section: General EQ on the main output, then the master volume (F-17)
    masterEq.process (busBuf.getWritePointer (0), busBuf.getWritePointer (1), num);

    const float g = globalVolume.load (std::memory_order_relaxed);
    for (int b = 0; b < kNumOutputBuses; ++b)
    {
        if (outputs[(size_t) b][0] == nullptr) continue;
        float peak = 0.0f;
        for (int c = 0; c < 2; ++c)
        {
            float* dst = outputs[(size_t) b][(size_t) c];
            if (dst == nullptr) continue;
            juce::FloatVectorOperations::copyWithMultiply (dst + offset, busBuf.getReadPointer (b * 2 + c), g, num);
            const auto range = juce::FloatVectorOperations::findMinAndMax (dst + offset, num);
            peak = juce::jmax (peak, range.getEnd(), -range.getStart());
        }
        busPeak[b].store (juce::jmax (peak, busPeak[b].load (std::memory_order_relaxed) * 0.94f), std::memory_order_relaxed);
    }
}

} // namespace linus
