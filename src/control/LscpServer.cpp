#include "control/LscpServer.h"

#include <juce_events/juce_events.h>

namespace linus
{

struct LscpServer::Client final : public juce::Thread
{
    Client (LscpServer& o, std::unique_ptr<juce::StreamingSocket> s)
        : juce::Thread ("LSCP client"), owner (o), socket (std::move (s)), interpreter (o.sampler) {}
    ~Client() override { socket->close(); stopThread (2000); }

    void send (const juce::String& text)
    {
        std::lock_guard<std::mutex> lock (writeMutex);   // never interleave a NOTIFY with a response
        const auto utf8 = text.toStdString();
        socket->write (utf8.data(), (int) utf8.size());
    }

    bool isSubscribed (const juce::String& e)
    {
        std::lock_guard<std::mutex> lock (subMutex);
        return subscriptions.count (e.toUpperCase()) > 0;
    }

    void run() override
    {
        juce::String pending;
        char buf[1024];
        while (! threadShouldExit() && socket->isConnected())
        {
            const int ready = socket->waitUntilReady (true, 200);
            if (ready < 0) break;
            if (ready == 0) continue;
            const int n = socket->read (buf, (int) sizeof (buf), false);
            if (n <= 0) break;
            pending += juce::String::fromUTF8 (buf, n);   // messages may arrive in fragments (F-27)
            int nl;
            while ((nl = pending.indexOfChar ('\n')) >= 0)
            {
                const auto line = pending.substring (0, nl).trimCharactersAtEnd ("\r");
                pending = pending.substring (nl + 1);
                handle (line);
                if (interpreter.quitRequested) { socket->close(); return; }
            }
        }
        socket->close();
    }

    void handle (const juce::String& line)
    {
        auto t = LscpInterpreter::tokenize (line);
        if (t.size() >= 2 && (t[0].equalsIgnoreCase ("SUBSCRIBE") || t[0].equalsIgnoreCase ("UNSUBSCRIBE")))
        {
            std::lock_guard<std::mutex> lock (subMutex);
            if (t[0].equalsIgnoreCase ("SUBSCRIBE")) subscriptions.insert (t[1].toUpperCase());
            else subscriptions.erase (t[1].toUpperCase());
            send ("OK\r\n");
            return;
        }
        if (owner.directExecutor)
        {
            juce::String response;
            owner.directExecutor ([&] { response = interpreter.execute (line); });
            if (response.isNotEmpty()) send (response);
            if (interpreter.quitRequested) socket->close();
            return;
        }
        // Everything else runs on the message thread, where the Sampler lives.
        struct Call { juce::String response; juce::WaitableEvent done; };
        auto call = std::make_shared<Call>();
        auto* self = this;
        juce::MessageManager::callAsync ([call, self, line] { call->response = self->interpreter.execute (line); call->done.signal(); });
        if (! call->done.wait (10000)) { send ("ERR:2:Timeout\r\n"); return; }
        if (call->response.isNotEmpty()) send (call->response);
    }

    LscpServer& owner;
    std::unique_ptr<juce::StreamingSocket> socket;
    LscpInterpreter interpreter;
    std::mutex writeMutex, subMutex;
    std::set<juce::String> subscriptions;
};

LscpServer::LscpServer (Sampler& s) : juce::Thread ("LSCP server"), sampler (s)
{
    sampler.addListener (this);
}

LscpServer::~LscpServer()
{
    sampler.removeListener (this);
    stop();
}

bool LscpServer::start (int p)
{
    stop();
    port = p;
    if (! listener.createListener (port, "127.0.0.1"))   // localhost only (F-31)
        return false;
    startThread();
    return true;
}

void LscpServer::stop()
{
    listener.close();
    stopThread (3000);
    std::lock_guard<std::mutex> lock (clientsMutex);
    clients.clear();
}

int LscpServer::clientCount() const
{
    std::lock_guard<std::mutex> lock (clientsMutex);
    return (int) clients.size();
}

void LscpServer::run()
{
    while (! threadShouldExit())
    {
        if (listener.waitUntilReady (true, 100) > 0)
        {
            std::unique_ptr<juce::StreamingSocket> s (listener.waitForNextConnection());
            if (s != nullptr)
            {
                auto c = std::make_unique<Client> (*this, std::move (s));
                c->startThread();
                std::lock_guard<std::mutex> lock (clientsMutex);
                clients.push_back (std::move (c));
            }
        }
        {
            std::lock_guard<std::mutex> lock (clientsMutex);
            clients.erase (std::remove_if (clients.begin(), clients.end(), [] (auto& c) { return ! c->isThreadRunning(); }), clients.end());
        }
        pollTelemetry();
    }
}

void LscpServer::broadcast (const juce::String& event, const juce::String& payload)
{
    std::lock_guard<std::mutex> lock (clientsMutex);
    for (auto& c : clients)
        if (c->isSubscribed (event))
            c->send ("NOTIFY:" + event + ":" + payload + "\r\n");
}

void LscpServer::pollTelemetry()
{
    auto& e = sampler.getEngine();
    const int total = e.totalVoices.load();
    if (total != lastTotalVoices)
    {
        lastTotalVoices = total;
        broadcast ("TOTAL_VOICE_COUNT", juce::String (total));
    }
    lastVoices.resize ((size_t) kMaxChannels, -1);
    for (int i = 0; i < kMaxChannels; ++i)
    {
        const int v = e.channel (i).voiceCount.load();
        if (v != lastVoices[(size_t) i])
        {
            lastVoices[(size_t) i] = v;
            if (e.channel (i).active.load()) broadcast ("VOICE_COUNT", juce::String (i) + " " + juce::String (v));
        }
    }
}

void LscpServer::samplerEvent (const SamplerEvent& ev)
{
    using T = SamplerEvent::Type;
    switch (ev.type)
    {
        case T::channelCount:        broadcast ("CHANNEL_COUNT", juce::String ((int) sampler.channelIds().size())); break;
        case T::channelInfo:         broadcast ("CHANNEL_INFO", juce::String (ev.id)); break;
        case T::fxSendCount:         broadcast ("FX_SEND_COUNT", juce::String (ev.id) + " " + juce::String ((int) sampler.fxSendIds (ev.id).size())); break;
        case T::fxSendInfo:          broadcast ("FX_SEND_INFO", juce::String (ev.id) + " " + juce::String (ev.sub)); break;
        case T::effectInstanceCount: broadcast ("EFFECT_INSTANCE_COUNT", juce::String ((int) sampler.effectIds().size())); break;
        case T::effectInstanceInfo:  broadcast ("EFFECT_INSTANCE_INFO", juce::String (ev.id)); break;
        case T::chainCount:          broadcast ("SEND_EFFECT_CHAIN_COUNT", "0 " + juce::String ((int) sampler.chainIds().size())); break;
        case T::chainInfo:           broadcast ("SEND_EFFECT_CHAIN_INFO", "0 " + juce::String (ev.id)); break;
        case T::mapCount:            broadcast ("MIDI_INSTRUMENT_MAP_COUNT", juce::String ((int) sampler.maps().ids().size())); break;
        case T::mapInfo:             broadcast ("MIDI_INSTRUMENT_MAP_INFO", juce::String (ev.id)); break;
        case T::midiInstrumentInfo:  broadcast ("MIDI_INSTRUMENT_INFO", juce::String (ev.id)); break;
        case T::globalInfo:          broadcast ("GLOBAL_INFO", "VOLUME " + juce::String (sampler.globalVolume(), 3)); break;
        case T::log:
        case T::sessionLoaded:       break;
    }
}

} // namespace linus
