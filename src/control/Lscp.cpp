#include "control/Lscp.h"

#include <map>

namespace linus
{

static const juce::String crlf ("\r\n");

static juce::String ok (int v = -1) { return (v >= 0 ? "OK[" + juce::String (v) + "]" : juce::String ("OK")) + crlf; }
static juce::String err (int code, const juce::String& msg) { return "ERR:" + juce::String (code) + ":" + msg + crlf; }

static juce::String fromResult (const Result& r)
{
    if (r.kind == Result::Kind::error) return err (r.code, r.message());
    if (r.kind == Result::Kind::warning)
        return (r.value >= 0 ? "WRN[" + juce::String (r.value) + "]:" : juce::String ("WRN:")) + juce::String (r.code) + ":" + r.message() + crlf;
    return ok (r.value);
}

static juce::String boolText (bool b) { return b ? "true" : "false"; }

static juce::String fileText (const juce::File& f) { return f.getFullPathName().replaceCharacter ('\\', '/'); }

juce::String LscpInterpreter::unescape (const juce::String& s)
{
    juce::String out;
    for (int i = 0; i < s.length(); ++i)
    {
        auto c = s[i];
        if (c != '\\' || i + 1 >= s.length()) { out << juce::String::charToString (c); continue; }
        auto n = s[++i];
        switch (n)
        {
            case 'n': out << "\n"; break;
            case 'r': out << "\r"; break;
            case 't': out << "\t"; break;
            case 'f': out << "\f"; break;
            case 'v': out << "\v"; break;
            case 'x':
            {
                const auto hex = s.substring (i + 1, i + 3);
                out << juce::String::charToString ((juce::juce_wchar) hex.getHexValue32());
                i += 2;
                break;
            }
            default:
                if (n >= '0' && n <= '7')
                {
                    const auto oct = s.substring (i, i + 3);
                    int v = 0; for (auto ch : oct) v = v * 8 + (int) (ch - '0');
                    out << juce::String::charToString ((juce::juce_wchar) v);
                    i += 2;
                }
                else out << juce::String::charToString (n);   // \' \" \\ and unknown
        }
    }
    return out;
}

juce::String LscpInterpreter::quote (const juce::String& s)
{
    return "'" + s.replace ("\\", "\\\\").replace ("'", "\\'") + "'";
}

juce::StringArray LscpInterpreter::tokenize (const juce::String& line)
{
    juce::StringArray t;
    int i = 0;
    const int n = line.length();
    while (i < n)
    {
        while (i < n && juce::CharacterFunctions::isWhitespace (line[i])) ++i;
        if (i >= n) break;
        if (line[i] == '\'' || line[i] == '"')
        {
            const auto q = line[i++];
            juce::String raw;
            while (i < n && line[i] != q)
            {
                if (line[i] == '\\' && i + 1 < n) { raw << juce::String::charToString (line[i]) << juce::String::charToString (line[i + 1]); i += 2; }
                else raw << juce::String::charToString (line[i++]);
            }
            ++i;
            t.add (unescape (raw));
        }
        else
        {
            const int start = i;
            while (i < n && ! juce::CharacterFunctions::isWhitespace (line[i])) ++i;
            t.add (line.substring (start, i));
        }
    }
    return t;
}

juce::String LscpInterpreter::execute (const juce::String& line)
{
    const auto trimmed = line.trim();
    if (trimmed.isEmpty() || trimmed.startsWithChar ('#')) return {};
    auto response = run (tokenize (trimmed));
    return echo ? trimmed + crlf + response : response;
}

int LscpInterpreter::runScript (const juce::String& script, juce::StringArray& errors)
{
    juce::StringArray lines;
    lines.addLines (script);
    int failed = 0;
    for (int i = 0; i < lines.size(); ++i)
    {
        const auto r = execute (lines[i]);
        if (r.startsWith ("ERR"))
        {
            ++failed;
            errors.add ("Line " + juce::String (i + 1) + ": " + r.trim());
        }
    }
    return failed;
}

// ------------------------------------------------------------------------------------------------

juce::String LscpInterpreter::run (const juce::StringArray& t)
{
    auto is = [&t] (std::initializer_list<const char*> words)
    {
        int i = 0;
        for (auto* w : words) { if (i >= t.size() || ! t[i].equalsIgnoreCase (w)) return false; ++i; }
        return true;
    };
    auto argI = [&t] (int i) { return t[i].getIntValue(); };
    auto argF = [&t] (int i) { return t[i].getFloatValue(); };
    auto need = [&t] (int n) { return t.size() >= n; };
    const juce::String syntax = err (1, "Syntax error");
    auto& s = sampler;

    // ---- connection (F-30)
    if (is ({ "SET", "ECHO" }) && need (3)) { echo = argI (2) != 0; return ok(); }
    if (is ({ "QUIT" })) { quitRequested = true; return {}; }

    // ---- server / engines
    if (is ({ "GET", "SERVER", "INFO" }))
        return "DESCRIPTION: Linus Sampler" + crlf + "VERSION: " + juce::String (JucePlugin_VersionString) + crlf
             + "PROTOCOL_VERSION: 1.7" + crlf + "INSTRUMENTS_DB_SUPPORT: no" + crlf + "." + crlf;
    if (is ({ "GET", "AVAILABLE_ENGINES" })) return juce::String ((int) FormatRegistry::instance().loaders().size()) + crlf;
    if (is ({ "LIST", "AVAILABLE_ENGINES" }))
    {
        juce::StringArray names;
        for (auto& l : FormatRegistry::instance().loaders()) names.add ("'" + l->engineName() + "'");
        return names.joinIntoString (",") + crlf;
    }
    if (is ({ "GET", "ENGINE", "INFO" }) && need (4))
    {
        auto* l = FormatRegistry::instance().loaderByEngine (t[3]);
        if (l == nullptr) return err (10, "Unknown engine");
        return "DESCRIPTION: " + l->description() + crlf + "VERSION: " + juce::String (JucePlugin_VersionString) + crlf + "." + crlf;
    }

    // ---- file inspection (F-09)
    if ((is ({ "LIST", "FILE", "INSTRUMENTS" }) || is ({ "GET", "FILE", "INSTRUMENTS" })) && need (4))
    {
        juce::File f (t[3]);
        auto* l = FormatRegistry::instance().loaderFor (f);
        std::vector<InstrumentInfo> infos; juce::String e;
        if (l == nullptr || ! l->listInstruments (f, infos, e)) return err (11, e.isNotEmpty() ? e : "Unsupported file");
        if (t[0].equalsIgnoreCase ("GET")) return juce::String ((int) infos.size()) + crlf;
        juce::StringArray ids; for (int i = 0; i < (int) infos.size(); ++i) ids.add (juce::String (i));
        return ids.joinIntoString (",") + crlf;
    }
    if (is ({ "GET", "FILE", "INSTRUMENT", "INFO" }) && need (6))
    {
        juce::File f (t[4]);
        auto* l = FormatRegistry::instance().loaderFor (f);
        std::vector<InstrumentInfo> infos; juce::String e;
        if (l == nullptr || ! l->listInstruments (f, infos, e)) return err (11, e.isNotEmpty() ? e : "Unsupported file");
        const int idx = argI (5);
        if (idx < 0 || idx >= (int) infos.size()) return err (12, "Instrument index out of range");
        auto& in = infos[(size_t) idx];
        auto keys = [] (const std::bitset<128>& b) { juce::StringArray a; for (int k = 0; k < 128; ++k) if (b[(size_t) k]) a.add (juce::String (k)); return a.joinIntoString (","); };
        return "NAME: " + in.name + crlf + "FORMAT_FAMILY: " + in.formatFamily + crlf + "FORMAT_VERSION: " + in.formatVersion + crlf
             + "PRODUCT: " + in.product + crlf + "ARTISTS: " + in.artists + crlf
             + "KEY_BINDINGS: " + keys (in.keyBindings) + crlf + "KEYSWITCH_BINDINGS: " + keys (in.keyswitchBindings) + crlf + "." + crlf;
    }

    // ---- channels (F-12..F-16)
    if (is ({ "ADD", "CHANNEL", "MIDI_INPUT" })) return "WRN:200:MIDI inputs are managed by the host or the standalone settings" + crlf;
    if (is ({ "ADD", "CHANNEL" })) return fromResult (s.addChannel());
    if (is ({ "REMOVE", "CHANNEL", "MIDI_INPUT" })) return "WRN:200:MIDI inputs are managed by the host or the standalone settings" + crlf;
    if (is ({ "REMOVE", "CHANNEL" }) && need (3)) return fromResult (s.removeChannel (argI (2)));
    if (is ({ "GET", "CHANNELS" })) return juce::String ((int) s.channelIds().size()) + crlf;
    if (is ({ "LIST", "CHANNELS" }))
    {
        juce::StringArray a; for (int c : s.channelIds()) a.add (juce::String (c));
        return a.joinIntoString (",") + crlf;
    }
    if (is ({ "LOAD", "ENGINE" }) && need (4))
    {
        if (FormatRegistry::instance().loaderByEngine (t[2]) == nullptr) return err (10, "Unknown engine");
        return s.isChannel (argI (3)) ? ok() : err (101, "Invalid sampler channel");
    }
    if (is ({ "LOAD", "INSTRUMENT" }))
    {
        const bool nonModal = need (3) && t[2].equalsIgnoreCase ("NON_MODAL");
        const int b = nonModal ? 3 : 2;
        if (! need (b + 3)) return syntax;
        return fromResult (s.loadInstrument (argI (b + 2), juce::File (t[b]), argI (b + 1), ! nonModal));
    }
    if (is ({ "GET", "CHANNEL", "INFO" }) && need (4))
    {
        const int ch = argI (3);
        if (! s.isChannel (ch)) return err (101, "Invalid sampler channel");
        const auto i = s.getChannelInfo (ch);
        const juce::String map = i.mapSetting == kMapNone ? "NONE" : i.mapSetting == kMapDefault ? "DEFAULT" : juce::String (i.mapSetting);
        return "ENGINE_NAME: " + (i.engineName.isNotEmpty() ? i.engineName : "NONE") + crlf
             + "VOLUME: " + juce::String (i.volume, 3) + crlf
             + "AUDIO_OUTPUT_DEVICE: 0" + crlf + "AUDIO_OUTPUT_CHANNELS: 2" + crlf
             + "AUDIO_OUTPUT_ROUTING: " + juce::String (i.outputBus * 2) + "," + juce::String (i.outputBus * 2 + 1) + crlf
             + "INSTRUMENT_FILE: " + (i.instrumentFile == juce::File() ? juce::String ("NONE") : fileText (i.instrumentFile)) + crlf
             + "INSTRUMENT_NR: " + juce::String (i.instrumentIndex) + crlf
             + "INSTRUMENT_NAME: " + (i.instrumentName.isNotEmpty() ? i.instrumentName : "NONE") + crlf
             + "INSTRUMENT_STATUS: " + juce::String (i.instrumentStatus) + crlf
             + "MIDI_INPUT_DEVICE: 0" + crlf + "MIDI_INPUT_PORT: 0" + crlf
             + "MIDI_INPUT_CHANNEL: " + (i.midiChannel == kMidiChannelOmni ? juce::String ("ALL") : juce::String (i.midiChannel)) + crlf
             + "MUTE: " + (i.mutedBySolo ? juce::String ("MUTED_BY_SOLO") : boolText (i.mute)) + crlf
             + "SOLO: " + boolText (i.solo) + crlf
             + "MIDI_INSTRUMENT_MAP: " + map + crlf + "." + crlf;
    }
    if (is ({ "GET", "CHANNEL", "VOICE_COUNT" }) && need (4))
        return s.isChannel (argI (3)) ? juce::String (s.getChannelInfo (argI (3)).voices) + crlf : err (101, "Invalid sampler channel");
    if (is ({ "GET", "CHANNEL", "STREAM_COUNT" }) && need (4))
        return s.isChannel (argI (3)) ? juce::String (s.getChannelInfo (argI (3)).streams) + crlf : err (101, "Invalid sampler channel");
    if (is ({ "GET", "CHANNEL", "BUFFER_FILL" }) && need (5)) return "NA" + crlf;
    if (is ({ "SET", "CHANNEL", "VOLUME" }) && need (5)) return fromResult (s.setChannelVolume (argI (3), argF (4)));
    if (is ({ "SET", "CHANNEL", "MUTE" }) && need (5)) return fromResult (s.setChannelMute (argI (3), argI (4) != 0));
    if (is ({ "SET", "CHANNEL", "SOLO" }) && need (5)) return fromResult (s.setChannelSolo (argI (3), argI (4) != 0));
    if (is ({ "SET", "CHANNEL", "MIDI_INPUT_CHANNEL" }) && need (5))
        return fromResult (s.setChannelMidiChannel (argI (3), t[4].equalsIgnoreCase ("ALL") ? kMidiChannelOmni : argI (4)));
    if (is ({ "SET", "CHANNEL", "AUDIO_OUTPUT_CHANNEL" }) && need (6))
        return fromResult (s.setChannelOutputBus (argI (3), juce::jlimit (0, kNumOutputBuses - 1, argI (5) / 2)));
    if (is ({ "SET", "CHANNEL", "MIDI_INSTRUMENT_MAP" }) && need (5))
    {
        const int m = t[4].equalsIgnoreCase ("NONE") ? kMapNone : t[4].equalsIgnoreCase ("DEFAULT") ? kMapDefault : argI (4);
        return fromResult (s.setChannelMap (argI (3), m));
    }
    if (is ({ "SET", "CHANNEL", "AUDIO_OUTPUT_DEVICE" }) || is ({ "SET", "CHANNEL", "MIDI_INPUT_DEVICE" })
        || is ({ "SET", "CHANNEL", "MIDI_INPUT_PORT" }) || is ({ "SET", "CHANNEL", "AUDIO_OUTPUT_TYPE" }) || is ({ "SET", "CHANNEL", "MIDI_INPUT_TYPE" }))
        return "WRN:200:Devices are managed by the host or the standalone settings" + crlf;
    if (is ({ "SEND", "CHANNEL", "MIDI_DATA" }) && need (7)) return "WRN:201:Use the on-screen keyboard to play notes" + crlf;
    if (is ({ "RESET", "CHANNEL" }) && need (3)) return fromResult (s.resetChannel (argI (2)));
    if (is ({ "RESET" })) return fromResult (s.reset());

    // ---- devices: accepted for compatibility with LinuxSampler scripts
    if (t.size() >= 2 && (t[1].containsIgnoreCase ("AUDIO_OUTPUT_DEVICE") || t[1].containsIgnoreCase ("MIDI_INPUT_DEVICE")
                          || t[1].containsIgnoreCase ("AUDIO_OUTPUT_DRIVER") || t[1].containsIgnoreCase ("MIDI_INPUT_DRIVER")
                          || t[1].containsIgnoreCase ("AUDIO_OUTPUT_CHANNEL") || t[1].containsIgnoreCase ("MIDI_INPUT_PORT")))
    {
        if (t[0].equalsIgnoreCase ("CREATE")) return "WRN[0]:200:Devices are managed by the host or the standalone settings" + crlf;
        return "WRN:200:Devices are managed by the host or the standalone settings" + crlf;
    }

    // ---- totals + global (F-07, F-08, F-17)
    if (is ({ "GET", "TOTAL_VOICE_COUNT_MAX" })) return juce::String (s.getEngine().peakVoices.load()) + crlf;
    if (is ({ "GET", "TOTAL_VOICE_COUNT" })) return juce::String (s.getEngine().totalVoices.load()) + crlf;
    if (is ({ "GET", "TOTAL_STREAM_COUNT" })) return juce::String (s.getEngine().totalStreams.load()) + crlf;
    if (is ({ "GET", "VOLUME" })) return juce::String (s.globalVolume(), 3) + crlf;
    if (is ({ "SET", "VOLUME" }) && need (3)) return fromResult (s.setGlobalVolume (argF (2)));
    if (is ({ "GET", "VOICES" })) return juce::String (s.voiceLimit()) + crlf;
    if (is ({ "SET", "VOICES" }) && need (3)) return fromResult (s.setVoiceLimit (argI (2)));
    if (is ({ "GET", "STREAMS" })) return juce::String (s.streamLimit()) + crlf;
    if (is ({ "SET", "STREAMS" }) && need (3)) return fromResult (s.setStreamLimit (argI (2)));

    // ---- FX sends (F-18)
    if (is ({ "CREATE", "FX_SEND" }) && need (4)) return fromResult (s.createFxSend (argI (2), argI (3), need (5) ? t[4] : juce::String()));
    if (is ({ "DESTROY", "FX_SEND" }) && need (4)) return fromResult (s.destroyFxSend (argI (2), argI (3)));
    if (is ({ "GET", "FX_SENDS" }) && need (3)) return juce::String ((int) s.fxSendIds (argI (2)).size()) + crlf;
    if (is ({ "LIST", "FX_SENDS" }) && need (3))
    {
        juce::StringArray a; for (int i : s.fxSendIds (argI (2))) a.add (juce::String (i));
        return a.joinIntoString (",") + crlf;
    }
    if (is ({ "GET", "FX_SEND", "INFO" }) && need (5))
    {
        const auto i = s.getFxSendInfo (argI (3), argI (4));
        if (i.id < 0) return err (122, "No such FX send");
        const int bus = i.outputBus < 0 ? kNumOutputBuses - 1 : i.outputBus;
        return "NAME: " + i.name + crlf + "MIDI_CONTROLLER: " + juce::String (i.controller) + crlf
             + "LEVEL: " + juce::String (i.level, 3) + crlf
             + "AUDIO_OUTPUT_ROUTING: " + juce::String (bus * 2) + "," + juce::String (bus * 2 + 1) + crlf
             + "EFFECT: " + (i.chain >= 0 ? juce::String (i.chain) + "," + juce::String (i.chainPosition) : juce::String ("NONE")) + crlf + "." + crlf;
    }
    if (is ({ "SET", "FX_SEND", "NAME" }) && need (6)) return fromResult (s.setFxSendName (argI (3), argI (4), t[5]));
    if (is ({ "SET", "FX_SEND", "LEVEL" }) && need (6)) return fromResult (s.setFxSendLevel (argI (3), argI (4), argF (5)));
    if (is ({ "SET", "FX_SEND", "MIDI_CONTROLLER" }) && need (6)) return fromResult (s.setFxSendController (argI (3), argI (4), argI (5)));
    if (is ({ "SET", "FX_SEND", "AUDIO_OUTPUT_CHANNEL" }) && need (7)) return fromResult (s.setFxSendOutputBus (argI (3), argI (4), argI (6) / 2));
    if (is ({ "SET", "FX_SEND", "EFFECT" }) && need (7)) return fromResult (s.setFxSendEffect (argI (3), argI (4), argI (5), argI (6)));
    if (is ({ "REMOVE", "FX_SEND", "EFFECT" }) && need (5)) return fromResult (s.removeFxSendEffect (argI (3), argI (4)));

    // ---- effects (F-19)
    if (is ({ "GET", "AVAILABLE_EFFECTS" })) return juce::String (EffectFactory::availableTypes().size()) + crlf;
    if (is ({ "LIST", "AVAILABLE_EFFECTS" }))
    {
        juce::StringArray a; for (int i = 0; i < EffectFactory::availableTypes().size(); ++i) a.add (juce::String (i));
        return a.joinIntoString (",") + crlf;
    }
    if (is ({ "GET", "EFFECT", "INFO" }) && need (4))
    {
        const auto types = EffectFactory::availableTypes();
        const int i = argI (3);
        if (i < 0 || i >= types.size()) return err (140, "No such effect");
        return "SYSTEM: LINUS" + crlf + "MODULE: builtin" + crlf + "NAME: " + types[i] + crlf + "DESCRIPTION: " + EffectFactory::descriptionFor (types[i]) + crlf + "." + crlf;
    }
    if (is ({ "CREATE", "EFFECT_INSTANCE" }) && need (3))
    {
        const auto types = EffectFactory::availableTypes();
        if (t.size() == 3 && t[2].containsOnly ("0123456789"))
        {
            const int i = argI (2);
            if (i < 0 || i >= types.size()) return err (140, "No such effect");
            return fromResult (s.createEffect (types[i]));
        }
        if (need (5)) return fromResult (s.createEffect (t[4]));   // CREATE EFFECT_INSTANCE <system> <module> <name>
        return syntax;
    }
    if (is ({ "DESTROY", "EFFECT_INSTANCE" }) && need (3)) return fromResult (s.destroyEffect (argI (2)));
    if (is ({ "GET", "EFFECT_INSTANCES" })) return juce::String ((int) s.effectIds().size()) + crlf;
    if (is ({ "LIST", "EFFECT_INSTANCES" }))
    {
        juce::StringArray a; for (int i : s.effectIds()) a.add (juce::String (i));
        return a.joinIntoString (",") + crlf;
    }
    if (is ({ "GET", "EFFECT_INSTANCE", "INFO" }) && need (4))
    {
        auto* fx = s.getEffect (argI (3));
        if (fx == nullptr) return err (141, "No such effect instance");
        return "SYSTEM: LINUS" + crlf + "MODULE: builtin" + crlf + "NAME: " + fx->getType() + crlf
             + "DESCRIPTION: " + EffectFactory::descriptionFor (fx->getType()) + crlf
             + "INPUT_CONTROLS: " + juce::String (fx->numParams()) + crlf + "." + crlf;
    }
    if (is ({ "GET", "EFFECT_INSTANCE_INPUT_CONTROL", "INFO" }) && need (5))
    {
        auto* fx = s.getEffect (argI (3));
        const int p = argI (4);
        if (fx == nullptr || p < 0 || p >= fx->numParams()) return err (143, "No such input control");
        auto& pr = fx->param (p);
        juce::String possibilities;
        if (pr.isChoice())
        {
            juce::StringArray q;
            for (auto& c : pr.choices) q.add (quote (c));
            possibilities = "POSSIBILITIES: " + q.joinIntoString (",") + crlf;
        }
        return "DESCRIPTION: " + pr.name + crlf + "VALUE: " + juce::String (pr.get(), 4) + crlf
             + "RANGE_MIN: " + juce::String (pr.minValue) + crlf + "RANGE_MAX: " + juce::String (pr.maxValue) + crlf
             + "DEFAULT: " + juce::String (pr.defaultValue) + crlf + possibilities + "." + crlf;
    }
    if (is ({ "SET", "EFFECT_INSTANCE_INPUT_CONTROL", "VALUE" }) && need (6)) return fromResult (s.setEffectParam (argI (3), argI (4), argF (5)));

    // ---- send effect chains (the device argument is accepted and ignored: chains belong to the plugin)
    if (is ({ "ADD", "SEND_EFFECT_CHAIN" })) return fromResult (s.addChain (0));
    if (is ({ "REMOVE", "SEND_EFFECT_CHAIN", "EFFECT" }) && need (6)) return fromResult (s.removeChainEffect (argI (4), argI (5)));
    if (is ({ "REMOVE", "SEND_EFFECT_CHAIN" }) && need (4)) return fromResult (s.removeChain (argI (3)));
    if (is ({ "GET", "SEND_EFFECT_CHAINS" })) return juce::String ((int) s.chainIds().size()) + crlf;
    if (is ({ "LIST", "SEND_EFFECT_CHAINS" }))
    {
        juce::StringArray a; for (int c : s.chainIds()) a.add (juce::String (c));
        return a.joinIntoString (",") + crlf;
    }
    if (is ({ "GET", "SEND_EFFECT_CHAIN", "INFO" }) && need (5))
    {
        juce::StringArray a; int n = 0;
        for (int id : s.chainEffects (argI (4))) if (id >= 0) { a.add (juce::String (id)); ++n; }
        return "EFFECT_COUNT: " + juce::String (n) + crlf + "EFFECT_SEQUENCE: " + a.joinIntoString (",") + crlf + "." + crlf;
    }
    if (is ({ "APPEND", "SEND_EFFECT_CHAIN", "EFFECT" }) && need (6)) return fromResult (s.appendChainEffect (argI (4), argI (5)));
    if (is ({ "INSERT", "SEND_EFFECT_CHAIN", "EFFECT" }) && need (7)) return fromResult (s.insertChainEffect (argI (4), argI (5), argI (6)));

    // ---- MIDI instrument maps (F-20)
    if (is ({ "ADD", "MIDI_INSTRUMENT_MAP" })) return fromResult (s.addMap (need (3) ? t[2] : juce::String()));
    if (is ({ "REMOVE", "MIDI_INSTRUMENT_MAP" }) && need (3))
    {
        if (t[2].equalsIgnoreCase ("ALL")) { for (int id : s.maps().ids()) s.removeMap (id); return ok(); }
        return fromResult (s.removeMap (argI (2)));
    }
    if (is ({ "GET", "MIDI_INSTRUMENT_MAPS" })) return juce::String ((int) s.maps().ids().size()) + crlf;
    if (is ({ "LIST", "MIDI_INSTRUMENT_MAPS" }))
    {
        juce::StringArray a; for (int id : s.maps().ids()) a.add (juce::String (id));
        return a.joinIntoString (",") + crlf;
    }
    if (is ({ "GET", "MIDI_INSTRUMENT_MAP", "INFO" }) && need (4))
    {
        auto* m = s.maps().get (argI (3));
        if (m == nullptr) return err (160, "No such MIDI instrument map");
        return "NAME: " + m->name + crlf + "DEFAULT: " + boolText (s.maps().defaultMap() == m->id) + crlf + "." + crlf;
    }
    if (is ({ "SET", "MIDI_INSTRUMENT_MAP", "NAME" }) && need (5))
        return s.maps().renameMap (argI (3), t[4]) ? ok() : err (160, "No such MIDI instrument map");
    if (is ({ "MAP", "MIDI_INSTRUMENT" }))
    {
        const bool nonModal = need (3) && t[2].equalsIgnoreCase ("NON_MODAL");
        const int b = nonModal ? 3 : 2;
        if (! need (b + 7)) return syntax;
        MapEntry e;
        e.engine = t[b + 3];
        e.file = juce::File (t[b + 4]);
        e.index = argI (b + 5);
        e.volume = argF (b + 6);
        int next = b + 7;
        if (next < t.size())
        {
            const auto m = t[next].toUpperCase();
            if (m == "ON_DEMAND" || m == "ON_DEMAND_HOLD" || m == "PERSISTENT")
            {
                e.mode = m == "PERSISTENT" ? LoadMode::persistent : m == "ON_DEMAND_HOLD" ? LoadMode::onDemandHold : LoadMode::onDemand;
                ++next;
            }
        }
        if (next < t.size()) e.name = t[next];
        return fromResult (s.mapInstrument (argI (b), argI (b + 1), argI (b + 2), e));
    }
    if (is ({ "UNMAP", "MIDI_INSTRUMENT" }) && need (5)) return fromResult (s.unmapInstrument (argI (2), argI (3), argI (4)));
    if (is ({ "CLEAR", "MIDI_INSTRUMENTS" }) && need (3))
    {
        if (t[2].equalsIgnoreCase ("ALL")) { s.maps().clearAll(); return ok(); }
        return s.maps().clear (argI (2)) ? ok() : err (160, "No such MIDI instrument map");
    }
    if ((is ({ "GET", "MIDI_INSTRUMENTS" }) || is ({ "LIST", "MIDI_INSTRUMENTS" })) && need (3))
    {
        juce::StringArray items; int count = 0;
        for (int id : s.maps().ids())
        {
            if (! t[2].equalsIgnoreCase ("ALL") && id != argI (2)) continue;
            for (auto& [key, e] : s.maps().get (id)->entries)
            {
                items.add ("{" + juce::String (id) + "," + juce::String (key.first) + "," + juce::String (key.second) + "}");
                ++count;
            }
        }
        return (t[0].equalsIgnoreCase ("GET") ? juce::String (count) : items.joinIntoString (",")) + crlf;
    }
    if (is ({ "GET", "MIDI_INSTRUMENT", "INFO" }) && need (6))
    {
        auto* e = s.maps().find (argI (3), argI (4), argI (5));
        if (e == nullptr) return err (162, "No such map entry");
        return "NAME: " + e->name + crlf + "ENGINE_NAME: " + e->engine + crlf + "INSTRUMENT_FILE: " + fileText (e->file) + crlf
             + "INSTRUMENT_NR: " + juce::String (e->index) + crlf + "LOAD_MODE: " + toString (e->mode) + crlf
             + "VOLUME: " + juce::String (e->volume, 3) + crlf + "." + crlf;
    }

    // Instruments database commands are not exposed over LSCP (the library lives in the UI process).
    if (t.size() >= 2 && t[1].containsIgnoreCase ("DB_INSTRUMENT")) return err (300, "Instruments database is not available over LSCP");

    return err (1, "Unknown or unsupported command");
}

// ------------------------------------------------------------------------------------------------

juce::String LscpInterpreter::exportScript (Sampler& s)
{
    juce::String o;
    o << "# Linus Sampler session (LSCP 1.7 subset)" << crlf
      << "# Exported " << juce::Time::getCurrentTime().toString (true, true) << crlf << crlf;
    o << "SET VOLUME " << juce::String (s.globalVolume(), 4) << crlf;
    o << "SET VOICES " << s.voiceLimit() << crlf;
    o << "SET STREAMS " << s.streamLimit() << crlf << crlf;

    // Ids are renumbered sequentially, because a fresh sampler hands them out from 0.
    std::map<int, int> mapIds, fxIds, chainIds;
    for (int id : s.maps().ids())
    {
        auto* m = s.maps().get (id);
        mapIds[id] = (int) mapIds.size();
        o << "ADD MIDI_INSTRUMENT_MAP " << quote (m->name) << crlf;
        for (auto& [key, e] : m->entries)
            o << "MAP MIDI_INSTRUMENT NON_MODAL " << mapIds[id] << " " << key.first << " " << key.second << " " << e.engine << " "
              << quote (fileText (e.file)) << " " << e.index << " " << juce::String (e.volume, 4) << " " << toString (e.mode)
              << " " << quote (e.name) << crlf;
    }
    for (int id : s.effectIds())
    {
        auto* fx = s.getEffect (id);
        fxIds[id] = (int) fxIds.size();
        o << "CREATE EFFECT_INSTANCE LINUS builtin " << quote (fx->getType()) << crlf;
        for (int p = 0; p < fx->numParams(); ++p)
            o << "SET EFFECT_INSTANCE_INPUT_CONTROL VALUE " << fxIds[id] << " " << p << " " << juce::String (fx->param (p).get(), 5) << crlf;
    }
    for (int c : s.chainIds())
    {
        chainIds[c] = (int) chainIds.size();
        o << "ADD SEND_EFFECT_CHAIN 0" << crlf;
        for (int id : s.chainEffects (c))
            if (id >= 0) o << "APPEND SEND_EFFECT_CHAIN EFFECT 0 " << chainIds[c] << " " << fxIds[id] << crlf;
    }
    if (! mapIds.empty() || ! fxIds.empty()) o << crlf;

    int n = 0;
    for (int ch : s.channelIds())
    {
        const auto i = s.getChannelInfo (ch);
        o << "ADD CHANNEL" << crlf;
        if (i.instrumentFile != juce::File())
        {
            auto* l = FormatRegistry::instance().loaderFor (i.instrumentFile);
            o << "LOAD ENGINE " << (l != nullptr ? l->engineName() : juce::String ("sfz")) << " " << n << crlf;
            o << "LOAD INSTRUMENT NON_MODAL " << quote (fileText (i.instrumentFile)) << " " << i.instrumentIndex << " " << n << crlf;
        }
        o << "SET CHANNEL VOLUME " << n << " " << juce::String (i.volume, 4) << crlf;
        if (i.mute) o << "SET CHANNEL MUTE " << n << " 1" << crlf;
        if (i.solo) o << "SET CHANNEL SOLO " << n << " 1" << crlf;
        o << "SET CHANNEL MIDI_INPUT_CHANNEL " << n << " " << (i.midiChannel == kMidiChannelOmni ? juce::String ("ALL") : juce::String (i.midiChannel)) << crlf;
        o << "SET CHANNEL AUDIO_OUTPUT_CHANNEL " << n << " 0 " << i.outputBus * 2 << crlf;
        o << "SET CHANNEL AUDIO_OUTPUT_CHANNEL " << n << " 1 " << i.outputBus * 2 + 1 << crlf;
        if (i.mapSetting != kMapNone)
            o << "SET CHANNEL MIDI_INSTRUMENT_MAP " << n << " "
              << (i.mapSetting == kMapDefault ? juce::String ("DEFAULT") : juce::String (mapIds[i.mapSetting])) << crlf;
        int sn = 0;
        for (int sid : s.fxSendIds (ch))
        {
            const auto f = s.getFxSendInfo (ch, sid);
            o << "CREATE FX_SEND " << n << " " << f.controller << " " << quote (f.name) << crlf;
            o << "SET FX_SEND LEVEL " << n << " " << sn << " " << juce::String (f.level, 4) << crlf;
            if (f.outputBus >= 0) o << "SET FX_SEND AUDIO_OUTPUT_CHANNEL " << n << " " << sn << " 0 " << f.outputBus * 2 << crlf;
            if (f.chain >= 0 && chainIds.count (f.chain))
                o << "SET FX_SEND EFFECT " << n << " " << sn << " " << chainIds[f.chain] << " " << f.chainPosition << crlf;
            ++sn;
        }
        o << crlf;
        ++n;
    }
    return o;
}

} // namespace linus
