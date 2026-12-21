#include "session/Session.h"

#include <map>

namespace linus::session
{

juce::ValueTree save (const Sampler& constSampler, const juce::ValueTree& extra)
{
    auto& s = const_cast<Sampler&> (constSampler);
    juce::ValueTree root ("LinusSamplerState");
    root.setProperty ("stateVersion", kStateVersion, nullptr);
    root.setProperty ("appVersion", JucePlugin_VersionString, nullptr);

    juce::ValueTree global ("Global");
    global.setProperty ("volume", s.globalVolume(), nullptr);
    global.setProperty ("voices", s.voiceLimit(), nullptr);
    global.setProperty ("streams", s.streamLimit(), nullptr);
    root.appendChild (global, nullptr);

    // Master section: General EQ on the main output
    {
        auto& eq = s.getEngine().masterEq;
        juce::ValueTree m ("MasterEq");
        m.setProperty ("on", eq.on.load(), nullptr);
        m.setProperty ("outputGain", eq.outputGainDb.load(), nullptr);
        for (int b = 0; b < MasterEq::kNumBands; ++b)
        {
            const auto p = eq.getBand (b);
            juce::ValueTree bt ("Band");
            bt.setProperty ("index", b, nullptr);
            bt.setProperty ("enabled", p.enabled, nullptr);
            bt.setProperty ("shape", (int) p.shape, nullptr);
            bt.setProperty ("freq", p.freqHz, nullptr);
            bt.setProperty ("gain", p.gainDb, nullptr);
            bt.setProperty ("q", p.q, nullptr);
            bt.setProperty ("slope", p.slopeDbOct, nullptr);
            const auto d = eq.getDynamics (b);
            bt.setProperty ("dynOn", d.on, nullptr);
            bt.setProperty ("dynThreshold", d.thresholdDb, nullptr);
            bt.setProperty ("dynRange", d.rangeDb, nullptr);
            bt.setProperty ("dynRatio", d.ratio, nullptr);
            bt.setProperty ("dynAttack", d.attackMs, nullptr);
            bt.setProperty ("dynRelease", d.releaseMs, nullptr);
            m.appendChild (bt, nullptr);
        }
        root.appendChild (m, nullptr);
    }

    juce::ValueTree fxs ("Effects");
    for (int id : s.effectIds())
    {
        auto* fx = s.getEffect (id);
        juce::ValueTree e ("Effect");
        e.setProperty ("id", id, nullptr);
        e.setProperty ("type", fx->getType(), nullptr);
        e.setProperty ("bypass", fx->bypass.load(), nullptr);
        for (int p = 0; p < fx->numParams(); ++p)
        {
            juce::ValueTree pt ("Param");
            pt.setProperty ("name", fx->param (p).name, nullptr);
            pt.setProperty ("value", fx->param (p).get(), nullptr);
            e.appendChild (pt, nullptr);
        }
        fxs.appendChild (e, nullptr);
    }
    root.appendChild (fxs, nullptr);

    juce::ValueTree chains ("Chains");
    for (int c : s.chainIds())
    {
        juce::ValueTree ct ("Chain");
        ct.setProperty ("id", c, nullptr);
        ct.setProperty ("bus", s.chainOutputBus (c), nullptr);
        const auto slots = s.chainEffects (c);
        for (int p = 0; p < (int) slots.size(); ++p)
            if (slots[(size_t) p] >= 0)
            {
                juce::ValueTree st ("Slot");
                st.setProperty ("position", p, nullptr);
                st.setProperty ("effect", slots[(size_t) p], nullptr);
                ct.appendChild (st, nullptr);
            }
        chains.appendChild (ct, nullptr);
    }
    root.appendChild (chains, nullptr);

    root.appendChild (s.maps().toValueTree(), nullptr);

    juce::ValueTree channels ("Channels");
    for (int ch : s.channelIds())
    {
        const auto info = s.getChannelInfo (ch);
        juce::ValueTree c ("Channel");
        c.setProperty ("id", ch, nullptr);
        c.setProperty ("file", info.instrumentFile.getFullPathName(), nullptr);
        c.setProperty ("index", info.instrumentIndex, nullptr);
        c.setProperty ("volume", info.volume, nullptr);
        c.setProperty ("mute", info.mute, nullptr);
        c.setProperty ("solo", info.solo, nullptr);
        c.setProperty ("midiChannel", info.midiChannel, nullptr);
        c.setProperty ("bus", info.outputBus, nullptr);
        c.setProperty ("map", info.mapSetting, nullptr);
        c.setProperty ("instrumentGain", s.getEngine().channel (ch).instrumentGain.load(), nullptr);
        for (int sid : s.fxSendIds (ch))
        {
            const auto fi = s.getFxSendInfo (ch, sid);
            juce::ValueTree st ("Send");
            st.setProperty ("id", sid, nullptr);
            st.setProperty ("name", fi.name, nullptr);
            st.setProperty ("controller", fi.controller, nullptr);
            st.setProperty ("level", fi.level, nullptr);
            st.setProperty ("bus", fi.outputBus, nullptr);
            st.setProperty ("chain", fi.chain, nullptr);
            st.setProperty ("position", fi.chainPosition, nullptr);
            c.appendChild (st, nullptr);
        }
        channels.appendChild (c, nullptr);
    }
    root.appendChild (channels, nullptr);

    if (extra.isValid())
    {
        auto copy = extra.createCopy();
        juce::ValueTree holder ("Extra");
        holder.appendChild (copy, nullptr);
        root.appendChild (holder, nullptr);
    }
    return root;
}

juce::ValueTree load (Sampler& s, const juce::ValueTree& root, bool modal)
{
    if (! root.hasType ("LinusSamplerState")) return {};
    const int version = root.getProperty ("stateVersion", 1);
    if (version < 2) return {};   // Phase 0 state carries no session data

    s.clearAll();

    const auto global = root.getChildWithName ("Global");
    if (global.isValid())
    {
        s.setGlobalVolume ((float) global.getProperty ("volume", 1.0f));
        s.setVoiceLimit ((int) global.getProperty ("voices", kDefaultVoiceLimit));
        s.setStreamLimit ((int) global.getProperty ("streams", kDefaultStreamLimit));
    }

    // Sessions from before the master EQ have no MasterEq node: clearAll() left it flat.
    const auto masterEq = root.getChildWithName ("MasterEq");
    if (masterEq.isValid())
    {
        auto& eq = s.getEngine().masterEq;
        eq.on.store ((bool) masterEq.getProperty ("on", true));
        eq.outputGainDb.store (juce::jlimit (-24.0f, 24.0f, (float) masterEq.getProperty ("outputGain", 0.0f)));
        for (auto bt : masterEq)
        {
            const int b = bt.getProperty ("index", -1);
            if (! juce::isPositiveAndBelow (b, MasterEq::kNumBands)) continue;
            auto p = MasterEq::defaultBand (b);
            p.enabled = bt.getProperty ("enabled", p.enabled);
            p.shape = (fx::geq::Shape) juce::jlimit (0, (int) fx::geq::Shape::Count - 1, (int) bt.getProperty ("shape", (int) p.shape));
            p.freqHz = bt.getProperty ("freq", p.freqHz);
            p.gainDb = bt.getProperty ("gain", p.gainDb);
            p.q = bt.getProperty ("q", p.q);
            p.slopeDbOct = bt.getProperty ("slope", p.slopeDbOct);
            eq.setBand (b, p);
            fx::geq::DynParams d;   // sessions without dynamics load with the band static
            d.on = bt.getProperty ("dynOn", d.on);
            d.thresholdDb = bt.getProperty ("dynThreshold", d.thresholdDb);
            d.rangeDb = bt.getProperty ("dynRange", d.rangeDb);
            d.ratio = bt.getProperty ("dynRatio", d.ratio);
            d.attackMs = bt.getProperty ("dynAttack", d.attackMs);
            d.releaseMs = bt.getProperty ("dynRelease", d.releaseMs);
            eq.setDynamics (b, d);
        }
        s.notify (SamplerEvent::Type::globalInfo);
    }

    std::map<int, int> effectIds;
    for (auto e : root.getChildWithName ("Effects"))
    {
        auto r = s.createEffect (e.getProperty ("type").toString());
        if (r.failed()) { s.log (LogLine::Level::warning, "Session: unknown effect " + e.getProperty ("type").toString()); continue; }
        effectIds[(int) e.getProperty ("id")] = r.value;
        auto* fx = s.getEffect (r.value);
        fx->bypass.store ((bool) e.getProperty ("bypass", false));
        for (auto p : e)
            if (auto* param = fx->findParam (p.getProperty ("name").toString()))
                param->set ((float) p.getProperty ("value"));
    }

    std::map<int, int> chainIds;
    for (auto c : root.getChildWithName ("Chains"))
    {
        auto r = s.addChain ((int) c.getProperty ("bus", 0));
        if (r.failed()) continue;
        chainIds[(int) c.getProperty ("id")] = r.value;
        std::vector<std::pair<int, int>> slots;
        for (auto st : c) slots.push_back ({ (int) st.getProperty ("position"), (int) st.getProperty ("effect") });
        std::sort (slots.begin(), slots.end());
        for (auto& [pos, eff] : slots)
            if (auto it = effectIds.find (eff); it != effectIds.end())
                s.appendChainEffect (r.value, it->second);
    }

    s.maps().fromValueTree (root.getChildWithName ("Maps"));
    s.notify (SamplerEvent::Type::mapCount);

    for (auto c : root.getChildWithName ("Channels"))
    {
        auto r = s.addChannel ((int) c.getProperty ("id", -1));
        if (r.failed()) continue;
        const int ch = r.value;
        s.setChannelVolume (ch, (float) c.getProperty ("volume", 1.0f));
        s.setChannelMute (ch, (bool) c.getProperty ("mute", false));
        s.setChannelSolo (ch, (bool) c.getProperty ("solo", false));
        s.setChannelMidiChannel (ch, (int) c.getProperty ("midiChannel", kMidiChannelOmni));
        s.setChannelOutputBus (ch, (int) c.getProperty ("bus", 0));
        const int map = c.getProperty ("map", kMapNone);
        if (s.setChannelMap (ch, map).failed()) s.setChannelMap (ch, kMapNone);

        for (auto st : c)
        {
            auto sr = s.createFxSend (ch, (int) st.getProperty ("controller", 91), st.getProperty ("name").toString());
            if (sr.failed()) continue;
            s.setFxSendLevel (ch, sr.value, (float) st.getProperty ("level", 0.0f));
            s.setFxSendOutputBus (ch, sr.value, (int) st.getProperty ("bus", -1));
            const int chain = st.getProperty ("chain", -1);
            if (auto it = chainIds.find (chain); it != chainIds.end())
                s.setFxSendEffect (ch, sr.value, it->second, (int) st.getProperty ("position", 0));
        }

        const juce::File file (c.getProperty ("file").toString());
        const int index = c.getProperty ("index", 0);
        if (file.getFullPathName().isNotEmpty())
        {
            auto lr = s.loadInstrument (ch, file, index, modal);
            if (lr.failed())
                s.markLoadFailed (ch, file, index, lr.message());
            else
                s.getEngine().channel (ch).instrumentGain.store ((float) c.getProperty ("instrumentGain", 1.0f));
        }
    }

    s.notify (SamplerEvent::Type::sessionLoaded);
    const auto extra = root.getChildWithName ("Extra");
    return extra.isValid() && extra.getNumChildren() > 0 ? extra.getChild (0) : juce::ValueTree();
}

bool saveToFile (const Sampler& s, const juce::File& file, const juce::ValueTree& extra)
{
    auto xml = save (s, extra).createXml();
    return xml != nullptr && xml->writeTo (file);
}

juce::ValueTree loadFromFile (Sampler& s, const juce::File& file, juce::String& error, bool modal)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr) { error = "Can't read session file " + file.getFullPathName(); return {}; }
    auto tree = juce::ValueTree::fromXml (*xml);
    if (! tree.hasType ("LinusSamplerState")) { error = "Not a Linus Sampler session"; return {}; }
    return load (s, tree, modal);
}

} // namespace linus::session
