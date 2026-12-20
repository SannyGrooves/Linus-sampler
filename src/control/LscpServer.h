#pragma once

#include "control/Lscp.h"

#include <juce_core/juce_core.h>

#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <vector>

namespace linus
{

/** Optional LSCP-compatible TCP server (F-27, F-28, F-30).
    Off by default and bound to 127.0.0.1 only, because LSCP has no authentication (F-31).
    Commands run on the message thread; NOTIFY lines are sent to subscribed clients. */
class LscpServer final : private juce::Thread, private Sampler::Listener
{
public:
    static constexpr int kDefaultPort = 8888;   // D-016: the analysed sources don't name a port

    explicit LscpServer (Sampler& s);
    ~LscpServer() override;

    bool start (int port = kDefaultPort);
    void stop();
    bool isRunning() const { return isThreadRunning(); }
    int getPort() const { return port; }
    int clientCount() const;

    /** Test hook: run commands synchronously on the client thread instead of the message thread. */
    std::function<void (std::function<void()>)> directExecutor;

private:
    struct Client;
    void run() override;
    void samplerEvent (const SamplerEvent& e) override;
    void broadcast (const juce::String& event, const juce::String& payload);
    void pollTelemetry();

    Sampler& sampler;
    juce::StreamingSocket listener;
    int port = kDefaultPort;
    mutable std::mutex clientsMutex;
    std::vector<std::unique_ptr<Client>> clients;
    int lastTotalVoices = -1;
    std::vector<int> lastVoices;
};

} // namespace linus
