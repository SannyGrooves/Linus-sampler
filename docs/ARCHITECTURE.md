# Architecture

Target architecture from `development-prompt.md` §4. Sections marked *(planned)* don't exist yet.

## Targets

| CMake target | What it is |
|---|---|
| `LinusSampler` | Shared code (static library): processor, editor, and from Phase 1 the engine |
| `LinusSampler_VST3` | `Linus Sampler.vst3` bundle |
| `LinusSampler_Standalone` | `Linus Sampler.exe` (JUCE standalone wrapper: audio/MIDI device settings built in) |
| `LinusTests` | Catch2 tests, linked against `LinusSampler`, with the allocation guard |

## Source layout

```
src/
├─ plugin/      PluginProcessor (thin wrapper), PluginEditor        ← Phase 0
├─ engine/      voices, sampler channels, voice stealing            (planned, Phase 1/4)
├─ formats/     FormatLoader, SFZ, SF2, GIG                         (planned, Phase 2)
├─ streaming/   SamplePool, DiskStreamer                            (planned, Phase 3)
├─ mixer/       channel strips, FX sends, output routing            (planned, Phase 4/5)
├─ fx/          effect instances, send chains                       (planned, Phase 5)
├─ library/     MIDI instrument maps, instrument DB, favourites     (planned, Phase 6)
├─ control/     CommandApi, EventBus, optional LSCP server          (planned, Phase 1/7)
├─ session/     state serialisation, session files, LSCP scripts    (planned, Phase 7)
└─ ui/          editor components                                   (planned, Phase 8)
tests/
├─ support/     AllocGuard                                          ← Phase 0
└─ unit/        processor + guard tests                             ← Phase 0
```

## I/O

- Outputs: `Main` (stereo, enabled) + `Aux 1..7` (stereo, disabled by default). No audio inputs. (D-004)
- MIDI: input only (host events in VST3; enabled MIDI devices in standalone).
- State: XML in `get/setStateInformation`, root `LinusSamplerState`, attribute `stateVersion` (currently 1).

## Threads (target)

Audio thread · disk-streaming thread(s) · loader/scan pool · message (UI) thread · optional network thread.
The UI talks to the engine only through `CommandApi` (commands) and `EventBus` (state/telemetry).
Real-time rules: development-prompt §3.4.
