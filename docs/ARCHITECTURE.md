# Architecture

This page describes how Linus Sampler is built as of version 0.9.0. The design decisions are in [DECISIONS.md](DECISIONS.md).

## Targets

| CMake target | What it is |
|---|---|
| `LinusSampler` | Shared code (static library): engine, formats, control layer, library, UI |
| `LinusSampler_VST3` | `Linus Sampler.vst3` bundle |
| `LinusSampler_Standalone` | `Linus Sampler.exe` (JUCE standalone wrapper with audio and MIDI device settings) |
| `LinusRender` | `linus-render` command-line offline renderer |
| `LinusTests` | Catch2 tests, linked against `LinusSampler`, with the allocation guard |
| `LinusAssets` | Fonts embedded as binary data |

## Source layout

```
src/
├─ engine/   Types, SampleData + SamplePool, Instrument/Region, Voice (envelope, filter),
│            DiskStreamer, Engine (channels, voices, stealing, mixing, routing)
├─ formats/  FormatLoader interface, FormatRegistry, SfzLoader, Sf2Loader, GIG stub
├─ fx/       EffectInstance, EffectFactory, Reverb/Delay/Chorus/Compressor/EQ
├─ library/  InstrumentMaps, InstrumentLibrary (JSON), Favourites (XML)
├─ control/  Sampler (command API, listeners, loads, delayed deletes), Lscp (interpreter),
│            LscpServer (localhost TCP), OfflineRender
├─ session/  Session save/load (ValueTree, stateVersion 2)
├─ content/  DemoContent (generated demo instruments, Sf2Writer)
├─ plugin/   PluginProcessor, PluginEditor (menus, layout, overlays)
└─ ui/       Theme + LookAndFeel, AppServices, HeaderBar, ChannelRack, Browser, Keyboard,
             Dialogs (Load, Effects, Settings, Console), DragPayload
tools/render-cli/   linus-render
tests/support/      AllocGuard, Fixtures
tests/unit/         Engine, Format, Control, Library, Processor, Golden, Ui, AllocGuard, Bench tests
```

## Threads

| Thread | Does | Talks to others through |
|---|---|---|
| Audio (host) | `Engine::process`: MIDI, voices, sends, chains, buses | atomics, lock-free FIFOs; never allocates, locks or does file I/O |
| Disk streamer | refills each streamed voice's ring buffer | per-stream state machine (free → claimed → active → closing) |
| Loader pool | parses SFZ/SF2 and loads samples | completion queue, applied by `Sampler::pump()` |
| Library scan pool | scans folders into the library | job table, `ChangeBroadcaster` |
| Message (UI) | editor, `Sampler` commands, `pump()` at 30 Hz, delayed deletes | `Sampler::Listener` events |
| LSCP server (optional) | localhost TCP connections | runs commands on the message thread |

## Data flow

1. A command (from the UI, an LSCP script or the server) calls the `Sampler`. It checks the arguments, then publishes the
   new value as an atomic, or swaps in a new immutable object (instrument, map, effect chain).
2. Objects the engine stopped using go to a *graveyard* and are deleted on the message thread 2 seconds later. This way
   the audio thread never frees memory.
3. Program changes arrive on the audio thread. They are queued in a FIFO and resolved on the message thread. The old
   instrument keeps playing until the new one is loaded (D-015).
4. The engine publishes telemetry (voice and stream counts, peaks, underruns, levels) as atomics. The UI reads them on
   its timer.

## I/O

- **Outputs:** `Main` (stereo, enabled) plus `Aux 1..7` (stereo, disabled by default). If an aux bus is disabled, its
  audio goes to the main bus. There are no audio inputs. (D-004)
- **MIDI:** input only.
- **State:** root `LinusSamplerState`, `stateVersion` 2. It contains the channels, FX sends, effects, chains, maps,
  settings and `uiState`.

## Build options

`ENABLE_LSCP_SERVER` is written into a generated `LinusConfig.h`, so switching it rebuilds only the files that use it. The
other options are `BUILD_TESTS`, `LINUS_LTO` and `ASIO_SDK_DIR`. On Linux, `JUCE_JACK=1` is set (D-018).
