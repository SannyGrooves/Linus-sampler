// Phases 5-7: FX sends and chains, MIDI instrument maps, sessions, LSCP interpreter and server.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "control/Lscp.h"
#include "control/LscpServer.h"
#include "session/Session.h"
#include "support/Fixtures.h"

#include <mutex>

using namespace linus;
using namespace linus::test;
using Catch::Matchers::WithinAbs;

namespace
{
/** Test effects with exactly known behaviour, inserted straight into an engine chain. */
struct AddFx final : public EffectInstance
{
    explicit AddFx (float v) : EffectInstance ("Add"), value (v) {}
    void prepare (double, int) override {}
    void reset() override {}
    void process (float* l, float* r, int n) noexcept override { for (int i = 0; i < n; ++i) { l[i] += value; r[i] += value; } }
    float value;
};
struct MulFx final : public EffectInstance
{
    explicit MulFx (float v) : EffectInstance ("Mul"), value (v) {}
    void prepare (double, int) override {}
    void reset() override {}
    void process (float* l, float* r, int n) noexcept override { for (int i = 0; i < n; ++i) { l[i] *= value; r[i] *= value; } }
    float value;
};

struct Rig
{
    juce::AudioBuffer<float> buf { kNumOutputBuses * 2, 256 };
    std::array<std::array<float*, 2>, kNumOutputBuses> outs {};
    Rig() { for (int b = 0; b < kNumOutputBuses; ++b) outs[(size_t) b] = { buf.getWritePointer (b * 2), buf.getWritePointer (b * 2 + 1) }; }
    void run (Sampler& s, const juce::MidiBuffer& m = {}) { s.process (outs, 256, m); }
    float bus (int b) const { return buf.getMagnitude (b * 2, 0, 256); }
};
} // namespace

TEST_CASE ("Send effect chains: order, entry position, in-use protection", "[fx][F-19]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("chain");
    Sampler s;
    const int ch = loadInto (s, fx.sineInstrument());
    const int send = s.createFxSend (ch, 91, "Reverb").value;
    const int chain = s.addChain (0).value;
    s.setFxSendEffect (ch, send, chain, 0);
    s.setFxSendLevel (ch, send, 1.0f);

    AddFx add (0.25f);
    MulFx mul (2.0f), zero (0.0f);
    auto& slots = s.getEngine().chain (chain).slots;
    Rig rig;

    SECTION ("effects run in series, in order")
    {
        slots[0].store (&add); slots[1].store (&mul);
        rig.run (s);   // channel is silent: chain output = (0 + 0.25) * 2
        CHECK_THAT (rig.buf.getSample (0, 100), WithinAbs (0.5, 1e-6));
        slots[0].store (&mul); slots[1].store (&add);
        rig.run (s);
        CHECK_THAT (rig.buf.getSample (0, 100), WithinAbs (0.25, 1e-6));
        slots[0].store (nullptr); slots[1].store (nullptr);
    }
    SECTION ("a send entering at position 1 skips effect 0")
    {
        slots[0].store (&zero); slots[1].store (&mul);
        juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 69, (juce::uint8) 127), 0);
        s.setChannelMute (ch, false);
        s.setChannelVolume (ch, 1.0f);
        s.setFxSendEffect (ch, send, chain, 0);
        // Dry signal muted via channel output on aux 1 (disabled -> main). Isolate the send: route channel to aux 2 and check main.
        s.setChannelOutputBus (ch, 2);
        rig.run (s, m);
        rig.run (s);
        CHECK (rig.bus (0) == 0.0f);            // entered before the zeroing effect
        s.setFxSendEffect (ch, send, chain, 1);
        rig.run (s);
        CHECK (rig.bus (0) > 0.1f);             // entered after it
        slots[0].store (nullptr); slots[1].store (nullptr);
    }
    SECTION ("built-in effects: create, insert, in-use, destroy")
    {
        const int r = s.createEffect ("Reverb").value;
        const int d = s.createEffect ("delay").value;
        const int c = s.createEffect ("Chorus").value;
        CHECK (s.createEffect ("Flanger9000").failed());
        CHECK (s.appendChainEffect (chain, r).ok());
        CHECK (s.appendChainEffect (chain, d).ok());
        CHECK (s.insertChainEffect (chain, 0, c).ok());
        CHECK (s.chainEffects (chain) == std::vector<int> { c, r, d, -1 });
        CHECK (s.appendChainEffect (chain, r).failed());      // one place only
        CHECK (s.destroyEffect (r).failed());                  // in use
        CHECK (s.removeChainEffect (chain, 1).ok());
        CHECK (s.chainEffects (chain) == std::vector<int> { c, d, -1, -1 });
        CHECK (s.destroyEffect (r).ok());
        CHECK (s.setEffectParam (d, 0, 250.0f).ok());
        CHECK_THAT (s.getEffect (d)->param (0).get(), WithinAbs (250.0, 1e-4));
        CHECK (s.setEffectParam (d, 99, 1.0f).failed());
        CHECK (s.removeChain (chain).ok());
        CHECK (s.getFxSendInfo (ch, send).chain == -1);        // send falls back to its bus
        CHECK_FALSE (s.getEffect (c)->inUse.load());
    }
}

TEST_CASE ("FX send level follows its MIDI controller smoothly", "[fx][F-18]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("sendcc");
    Sampler s;
    const int ch = loadInto (s, fx.sineInstrument ("loop_mode=loop_continuous loop_start=0 loop_end=47999"));
    s.setChannelOutputBus (ch, 1);              // dry to aux 1
    const int send = s.createFxSend (ch, 91, "Reverb send").value;
    s.setFxSendOutputBus (ch, send, 2);         // send to aux 2
    Rig rig;

    juce::MidiBuffer m;
    m.addEvent (juce::MidiMessage::noteOn (1, 69, (juce::uint8) 127), 0);
    rig.run (s, m);
    rig.run (s);
    CHECK (rig.bus (2) == 0.0f);                // level 0 at start

    juce::AudioBuffer<float> trace (2, 256 * 8);
    juce::MidiBuffer cc;
    cc.addEvent (juce::MidiMessage::controllerEvent (1, 91, 127), 0);
    for (int i = 0; i < 8; ++i)
    {
        rig.run (s, i == 0 ? cc : juce::MidiBuffer());
        trace.copyFrom (0, i * 256, rig.buf, 2 * 2, 0, 256);
    }
    CHECK_THAT (s.getFxSendInfo (ch, send).level, WithinAbs (1.0, 1e-6));
    CHECK (rig.bus (2) > 0.3f);
    CHECK (maxStep (trace, 0) < 0.08f);          // ramped, no zipper/step

    // Default routing: the last enabled aux bus (F-18)
    s.setFxSendOutputBus (ch, send, -1);
    rig.run (s);
    CHECK (rig.bus (7) > 0.3f);
}

TEST_CASE ("MIDI instrument maps and program changes", "[maps][F-20]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("maps");
    fx.wav ("a.wav", 220.0, 1.0);
    fx.wav ("b.wav", 330.0, 1.0);
    auto fa = fx.sfz ("a.sfz", "<region> sample=a.wav\n");
    auto fb = fx.sfz ("b.sfz", "<region> sample=b.wav\n");
    Sampler s;
    const int ch = loadInto (s, fa);
    Rig rig;
    auto program = [&] (int bank, int prog)
    {
        juce::MidiBuffer m;
        m.addEvent (juce::MidiMessage::controllerEvent (1, 0, bank / 128), 0);
        m.addEvent (juce::MidiMessage::controllerEvent (1, 32, bank % 128), 1);
        m.addEvent (juce::MidiMessage::programChange (1, prog), 2);
        rig.run (s, m);
        REQUIRE (s.waitForLoads (5000));
    };

    // No maps yet: program changes are ignored
    program (0, 1);
    CHECK (s.getChannelInfo (ch).instrumentName == "a");

    const int map = s.addMap ("General MIDI").value;
    CHECK (s.maps().defaultMap() == map);
    MapEntry e; e.file = fb; e.name = "B"; e.volume = 0.5f; e.mode = LoadMode::onDemand;
    REQUIRE (s.mapInstrument (map, 129, 1, e).ok());

    SECTION ("NONE ignores program changes")
    {
        program (129, 1);
        CHECK (s.getChannelInfo (ch).instrumentName == "a");
    }
    SECTION ("DEFAULT map switches the instrument, with the entry volume")
    {
        s.setChannelMap (ch, kMapDefault);
        program (129, 1);
        CHECK (s.getChannelInfo (ch).instrumentName == "b");
        CHECK_THAT (s.getEngine().channel (ch).instrumentGain.load(), WithinAbs (0.5, 1e-6));
        program (0, 1);   // unmapped -> unchanged
        CHECK (s.getChannelInfo (ch).instrumentName == "b");
    }
    SECTION ("deleting the assigned map falls back to NONE")
    {
        s.setChannelMap (ch, map);
        REQUIRE (s.removeMap (map).ok());
        CHECK (s.getChannelInfo (ch).mapSetting == kMapNone);
    }
    SECTION ("load modes")
    {
        s.setChannelMap (ch, map);
        MapEntry p = e; p.file = fa; p.mode = LoadMode::persistent; p.name = "A";
        s.mapInstrument (map, 0, 5, p);
        REQUIRE (s.waitForLoads (5000));
        CHECK (s.cachedMapInstrumentCount() == 1);          // PERSISTENT: loaded right away

        program (129, 1);                                    // ON_DEMAND entry b
        CHECK (s.getChannelInfo (ch).instrumentName == "b");
        program (0, 5);                                      // switch away: b no longer used
        s.collectGarbage (true);
        s.pump();
        CHECK (s.cachedMapInstrumentCount() == 1);          // only the persistent one stays

        MapEntry h = e; h.mode = LoadMode::onDemandHold;
        s.mapInstrument (map, 129, 1, h);
        program (129, 1);
        program (0, 5);
        s.collectGarbage (true);
        s.pump();
        CHECK (s.cachedMapInstrumentCount() == 2);          // HOLD keeps b after first use
    }
}

TEST_CASE ("Sessions round-trip everything", "[session][F-23]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("session");
    auto file = fx.sineInstrument();
    Sampler a;
    a.prepare (48000.0, 256);
    a.setGlobalVolume (0.8f);
    a.setVoiceLimit (64);
    a.setStreamLimit (100);
    const int rev = a.createEffect ("Reverb").value;
    a.setEffectParam (rev, 0, 0.33f);
    const int chain = a.addChain (3).value;
    a.appendChainEffect (chain, rev);
    const int map = a.addMap ("GM").value;
    MapEntry e; e.file = file; e.name = "Sine"; e.mode = LoadMode::onDemandHold; e.volume = 0.7f;
    a.mapInstrument (map, 0, 7, e);

    a.addChannel();                         // channel 0 (left empty)
    const int ch = a.addChannel().value;    // channel 1
    a.removeChannel (0);                    // channel numbers stay stable
    a.loadInstrument (ch, file, 0, true);
    a.setChannelVolume (ch, 0.6f);
    a.setChannelSolo (ch, true);
    a.setChannelMidiChannel (ch, 9);
    a.setChannelOutputBus (ch, 4);
    a.setChannelMap (ch, map);
    const int send = a.createFxSend (ch, 93, "Chorus send").value;
    a.setFxSendLevel (ch, send, 0.42f);
    a.setFxSendEffect (ch, send, chain, 0);

    juce::ValueTree extra ("UiState");
    extra.setProperty ("selectedChannel", ch, nullptr);
    auto state = session::save (a, extra);
    auto xml = state.createXml();
    REQUIRE (xml != nullptr);

    Sampler b;
    b.prepare (48000.0, 256);
    b.addChannel();   // existing state is replaced
    auto restoredExtra = session::load (b, juce::ValueTree::fromXml (*xml), true);
    CHECK ((int) restoredExtra.getProperty ("selectedChannel") == ch);

    CHECK_THAT (b.globalVolume(), WithinAbs (0.8, 1e-5));
    CHECK (b.voiceLimit() == 64);
    CHECK (b.streamLimit() == 100);
    REQUIRE (b.channelIds() == std::vector<int> { ch });
    auto i = b.getChannelInfo (ch);
    CHECK (i.instrumentFile == file);
    CHECK (i.instrumentStatus == 100);
    CHECK_THAT (i.volume, WithinAbs (0.6, 1e-5));
    CHECK (i.solo);
    CHECK (i.midiChannel == 9);
    CHECK (i.outputBus == 4);
    CHECK (i.mapSetting == 0);
    REQUIRE (b.fxSendIds (ch).size() == 1);
    auto f = b.getFxSendInfo (ch, b.fxSendIds (ch)[0]);
    CHECK (f.name == "Chorus send");
    CHECK (f.controller == 93);
    CHECK_THAT (f.level, WithinAbs (0.42, 1e-5));
    CHECK (f.chain == b.chainIds()[0]);
    REQUIRE (b.chainIds().size() == 1);
    CHECK (b.chainOutputBus (b.chainIds()[0]) == 3);
    const int restoredFx = b.chainEffects (b.chainIds()[0])[0];
    REQUIRE (restoredFx >= 0);
    CHECK_THAT (b.getEffect (restoredFx)->param (0).get(), WithinAbs (0.33, 1e-5));
    auto* me = b.maps().find (0, 0, 7);
    REQUIRE (me != nullptr);
    CHECK (me->mode == LoadMode::onDemandHold);
    CHECK_THAT (me->volume, WithinAbs (0.7, 1e-5));
}

TEST_CASE ("Session restore with a missing instrument file", "[session][F-23]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("missing");
    auto file = fx.sineInstrument();
    Sampler a;
    loadInto (a, file);
    auto state = session::save (a);
    file.deleteFile();

    Sampler b;
    b.prepare (48000.0, 256);
    REQUIRE_NOTHROW (session::load (b, state, false));
    REQUIRE (b.channelIds().size() == 1);
    auto info = b.getChannelInfo (b.channelIds()[0]);
    CHECK (info.instrumentStatus < -1);
    CHECK (info.instrumentFile == file);       // remembered for relinking
    CHECK (info.loadError.contains ("not found"));
}

TEST_CASE ("LSCP tokenizer and escapes", "[lscp][F-29]")
{
    auto t = LscpInterpreter::tokenize ("LOAD INSTRUMENT NON_MODAL 'D:/Sounds/It\\'s a \\x41.sfz' 0 1");
    REQUIRE (t.size() == 6);
    CHECK (t[3] == "D:/Sounds/It's a A.sfz");
    CHECK (LscpInterpreter::unescape ("a\\\\b\\101\\n") == "a\\bA\n");
    CHECK (LscpInterpreter::quote ("It's \\") == "'It\\'s \\\\'");
}

TEST_CASE ("LSCP commands", "[lscp][F-27]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("lscp");
    auto file = fx.sineInstrument();
    Sampler s;
    s.prepare (48000.0, 256);
    LscpInterpreter lscp (s);

    CHECK (lscp.execute ("ADD CHANNEL") == "OK[0]\r\n");
    CHECK (lscp.execute ("ADD CHANNEL") == "OK[1]\r\n");
    CHECK (lscp.execute ("GET CHANNELS") == "2\r\n");
    CHECK (lscp.execute ("LIST CHANNELS") == "0,1\r\n");
    CHECK (lscp.execute ("LIST AVAILABLE_ENGINES") == "'sfz','sf2','gig'\r\n");
    CHECK (lscp.execute ("LOAD ENGINE sfz 0") == "OK\r\n");
    CHECK (lscp.execute ("LOAD INSTRUMENT " + LscpInterpreter::quote (file.getFullPathName()) + " 0 0") == "OK\r\n");
    CHECK (lscp.execute ("SET CHANNEL VOLUME 0 0.5") == "OK\r\n");
    CHECK (lscp.execute ("SET CHANNEL SOLO 1 1") == "OK\r\n");
    CHECK (lscp.execute ("SET CHANNEL MIDI_INPUT_CHANNEL 0 3") == "OK\r\n");
    CHECK (lscp.execute ("SET CHANNEL AUDIO_OUTPUT_CHANNEL 0 0 4") == "OK\r\n");

    const auto info = lscp.execute ("GET CHANNEL INFO 0");
    CHECK (info.contains ("ENGINE_NAME: sfz\r\n"));
    CHECK (info.contains ("VOLUME: 0.500\r\n"));
    CHECK (info.contains ("INSTRUMENT_NAME: sine\r\n"));
    CHECK (info.contains ("INSTRUMENT_STATUS: 100\r\n"));
    CHECK (info.contains ("MIDI_INPUT_CHANNEL: 3\r\n"));
    CHECK (info.contains ("AUDIO_OUTPUT_ROUTING: 4,5\r\n"));
    CHECK (info.contains ("MUTE: MUTED_BY_SOLO\r\n"));
    CHECK (info.endsWith (".\r\n"));

    CHECK (lscp.execute ("CREATE FX_SEND 0 91 'Rev'") == "OK[0]\r\n");
    CHECK (lscp.execute ("SET FX_SEND LEVEL 0 0 0.25") == "OK\r\n");
    CHECK (lscp.execute ("GET FX_SEND INFO 0 0").contains ("MIDI_CONTROLLER: 91"));
    CHECK (lscp.execute ("CREATE EFFECT_INSTANCE LINUS builtin 'Reverb'") == "OK[0]\r\n");
    CHECK (lscp.execute ("ADD SEND_EFFECT_CHAIN 0") == "OK[0]\r\n");
    CHECK (lscp.execute ("APPEND SEND_EFFECT_CHAIN EFFECT 0 0 0") == "OK[0]\r\n");
    CHECK (lscp.execute ("SET FX_SEND EFFECT 0 0 0 0") == "OK\r\n");
    CHECK (lscp.execute ("DESTROY EFFECT_INSTANCE 0").startsWith ("ERR:142"));
    CHECK (lscp.execute ("ADD MIDI_INSTRUMENT_MAP 'GM'") == "OK[0]\r\n");
    CHECK (lscp.execute ("MAP MIDI_INSTRUMENT 0 0 5 sfz " + LscpInterpreter::quote (file.getFullPathName()) + " 0 0.8 ON_DEMAND_HOLD 'Sine'") == "OK\r\n");
    CHECK (lscp.execute ("GET MIDI_INSTRUMENT INFO 0 0 5").contains ("LOAD_MODE: ON_DEMAND_HOLD"));
    CHECK (lscp.execute ("SET VOICES 32") == "OK\r\n");
    CHECK (lscp.execute ("GET VOICES") == "32\r\n");
    CHECK (lscp.execute ("CREATE AUDIO_OUTPUT_DEVICE ASIO CARD=0").startsWith ("WRN"));
    CHECK (lscp.execute ("REMOVE CHANNEL 9").startsWith ("ERR:101"));
    CHECK (lscp.execute ("BLAH").startsWith ("ERR"));
    CHECK (lscp.execute ("# just a comment").isEmpty());
    CHECK (lscp.execute ("GET SERVER INFO").contains ("PROTOCOL_VERSION: 1.7"));
    lscp.echo = true;
    CHECK (lscp.execute ("GET VOICES") == "GET VOICES\r\n32\r\n");
}

TEST_CASE ("LSCP script export re-imports to the same state", "[lscp][F-23]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("lscpscript");
    auto file = fx.sineInstrument();
    Sampler a;
    a.prepare (48000.0, 256);
    a.setGlobalVolume (0.7f);
    const int map = a.addMap ("It's GM").value;
    MapEntry e; e.file = file; e.name = "Sine"; e.mode = LoadMode::persistent;
    a.mapInstrument (map, 3, 4, e);
    const int fxId = a.createEffect ("Delay").value;
    a.setEffectParam (fxId, 0, 500.0f);
    const int chain = a.addChain().value;
    a.appendChainEffect (chain, fxId);
    for (int i = 0; i < 3; ++i)
    {
        const int ch = a.addChannel().value;
        a.loadInstrument (ch, file, 0, true);
        a.setChannelVolume (ch, 0.1f * (i + 1));
        a.setChannelOutputBus (ch, i);
        a.setChannelMidiChannel (ch, i == 0 ? kMidiChannelOmni : i);
    }
    a.setChannelMute (2, true);
    a.setChannelMap (1, kMapDefault);
    const int send = a.createFxSend (1, 12, "Throw").value;
    a.setFxSendLevel (1, send, 0.3f);
    a.setFxSendEffect (1, send, chain, 0);
    REQUIRE (a.waitForLoads (5000));

    const auto script = LscpInterpreter::exportScript (a);
    INFO (script);

    Sampler b;
    b.prepare (48000.0, 256);
    LscpInterpreter lscp (b);
    juce::StringArray errors;
    CHECK (lscp.runScript (script, errors) == 0);
    INFO (errors.joinIntoString ("\n"));
    REQUIRE (b.waitForLoads (5000));

    CHECK_THAT (b.globalVolume(), WithinAbs (0.7, 1e-4));
    REQUIRE (b.channelIds().size() == 3);
    for (int i = 0; i < 3; ++i)
    {
        auto ia = a.getChannelInfo (i), ib = b.getChannelInfo (i);
        CHECK (ib.instrumentFile == ia.instrumentFile);
        CHECK (ib.instrumentStatus == 100);
        CHECK_THAT (ib.volume, WithinAbs (ia.volume, 1e-4));
        CHECK (ib.outputBus == ia.outputBus);
        CHECK (ib.midiChannel == ia.midiChannel);
        CHECK (ib.mute == ia.mute);
        CHECK (ib.mapSetting == ia.mapSetting);
    }
    REQUIRE (b.fxSendIds (1).size() == 1);
    CHECK_THAT (b.getFxSendInfo (1, 0).level, WithinAbs (0.3, 1e-4));
    CHECK (b.getFxSendInfo (1, 0).chain == 0);
    REQUIRE (b.maps().get (0) != nullptr);
    CHECK (b.maps().get (0)->name == "It's GM");
    CHECK (b.maps().find (0, 3, 4) != nullptr);
    CHECK_THAT (b.getEffect (b.chainEffects (0)[0])->param (0).get(), WithinAbs (500.0, 1e-3));
}

TEST_CASE ("LSCP server: localhost TCP, commands and NOTIFY events", "[lscp][server][F-28][F-31]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("server");
    auto file = fx.sineInstrument();
    Sampler s;
    s.prepare (48000.0, 256);
    LscpServer server (s);
    std::mutex samplerMutex;
    server.directExecutor = [&] (std::function<void()> f) { std::lock_guard<std::mutex> l (samplerMutex); f(); };

    int port = 18888 + juce::Random::getSystemRandom().nextInt (2000);
    REQUIRE (server.start (port));

    juce::StreamingSocket client;
    REQUIRE (client.connect ("127.0.0.1", port, 2000));
    auto sendLine = [&] (const juce::String& line) { auto t = (line + "\r\n").toStdString(); client.write (t.data(), (int) t.size()); };
    auto readUntil = [&] (const juce::String& marker, int timeoutMs = 3000)
    {
        juce::String got;
        char buf[512];
        const auto until = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
        while (! got.contains (marker) && juce::Time::getMillisecondCounter() < until)
            if (client.waitUntilReady (true, 50) > 0)
            {
                const int n = client.read (buf, sizeof (buf), false);
                if (n <= 0) break;
                got += juce::String::fromUTF8 (buf, n);
            }
        return got;
    };

    sendLine ("SUBSCRIBE CHANNEL_INFO");
    CHECK (readUntil ("OK").contains ("OK"));
    sendLine ("SUBSCRIBE VOICE_COUNT");
    readUntil ("OK");
    sendLine ("ADD CHANNEL");
    CHECK (readUntil ("OK[0]").contains ("OK[0]"));
    sendLine ("LOAD INSTRUMENT " + LscpInterpreter::quote (file.getFullPathName()) + " 0 0");
    CHECK (readUntil ("NOTIFY:CHANNEL_INFO:0").contains ("NOTIFY:CHANNEL_INFO:0"));
    sendLine ("SET CHANNEL VOLUME 0 0.5");
    readUntil ("OK");

    // Play a note so VOICE_COUNT changes
    {
        std::lock_guard<std::mutex> l (samplerMutex);
        Rig rig;
        juce::MidiBuffer m;
        m.addEvent (juce::MidiMessage::noteOn (1, 69, (juce::uint8) 100), 0);
        rig.run (s, m);
    }
    CHECK (readUntil ("NOTIFY:VOICE_COUNT:0 1").contains ("NOTIFY:VOICE_COUNT:0 1"));

    sendLine ("GET CHANNEL INFO 0");
    CHECK (readUntil ("\r\n.\r\n").contains ("VOLUME: 0.500"));
    sendLine ("QUIT");
    client.close();
    server.stop();
    CHECK_FALSE (server.isRunning());

    // Bound to localhost only: the listener refuses to be created on other interfaces by design.
    juce::StreamingSocket probe;
    CHECK_FALSE (probe.connect ("127.0.0.1", port, 300));
}
