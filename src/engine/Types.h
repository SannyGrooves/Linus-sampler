#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace linus
{

// Engine-wide fixed sizes. Everything the audio thread touches is preallocated to these sizes,
// so adding channels, voices, sends or effects never allocates on the audio thread (KI-1).
constexpr int kMaxChannels      = 16;   // sampler channels ("parts") per instance (F-12)
constexpr int kVoicePoolSize    = 320;  // voices incl. headroom for voices fading out after a steal
constexpr int kMaxVoiceLimit    = 256;  // upper bound for the user voice limit (F-08)
constexpr int kDefaultVoiceLimit = 128;
constexpr int kStreamPoolSize   = 256;  // disk stream slots (F-07)
constexpr int kDefaultStreamLimit = 200;
constexpr int kMaxSubBlock      = 512;  // internal processing block; host blocks are split into these
constexpr int kNumOutputBuses   = 8;    // main + 7 aux stereo (D-004)
constexpr int kMaxFxSends       = 4;    // FX sends per channel (F-18)
constexpr int kMaxChains        = 4;    // send effect chains (F-19)
constexpr int kMaxChainSlots    = 4;    // effects per chain

/** MIDI channel setting of a sampler channel: 0..15 or omni. UI shows 1..16 (F-14). */
constexpr int kMidiChannelOmni = -1;

/** Channel MIDI instrument map assignment (F-20). */
constexpr int kMapNone    = -1;
constexpr int kMapDefault = -2;

/** Instrument load status, same meaning as LSCP INSTRUMENT_STATUS (F-13). */
constexpr int kStatusNothingLoaded = -1;

enum class LoadMode { onDemand, onDemandHold, persistent };

inline const char* toString (LoadMode m)
{
    switch (m)
    {
        case LoadMode::onDemand:     return "ON_DEMAND";
        case LoadMode::onDemandHold: return "ON_DEMAND_HOLD";
        case LoadMode::persistent:   return "PERSISTENT";
    }
    return "ON_DEMAND";
}

/** Result of a command, mirroring LSCP's OK / WRN / ERR (development-prompt §4). */
struct Result
{
    enum class Kind { ok, warning, error };
    Kind kind = Kind::ok;
    int code = 0;
    int value = -1;          // e.g. new channel id ("OK[n]")
    const char* staticMessage = nullptr;
    std::array<char, 200> text {};

    bool ok() const noexcept    { return kind != Kind::error; }
    bool failed() const noexcept { return kind == Kind::error; }

    static Result success (int v = -1) { Result r; r.value = v; return r; }
    static Result error (int c, const char* msg);
    static Result warning (int c, const char* msg, int v = -1);
    const char* message() const noexcept { return text[0] != 0 ? text.data() : (staticMessage ? staticMessage : ""); }
};

inline Result Result::error (int c, const char* msg)
{
    Result r; r.kind = Kind::error; r.code = c;
    int i = 0; for (; msg && msg[i] && i < (int) r.text.size() - 1; ++i) r.text[(size_t) i] = msg[i];
    r.text[(size_t) i] = 0;
    return r;
}

inline Result Result::warning (int c, const char* msg, int v)
{
    Result r = error (c, msg); r.kind = Kind::warning; r.value = v;
    return r;
}

} // namespace linus
