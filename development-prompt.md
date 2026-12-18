# Development Prompt: Clean-Room JUCE 8 Sampler for Windows (VST3 + Standalone .exe)

> Give this whole file to a coding agent as its task. It is self-contained.
> Requirements baseline: `features.md` (feature IDs `F-xx`, known issues `KI-x`).
> Reporting: `phase-reports/phase-NN-report.md` (one template per phase, already in the repo).

---

## 1. Role

You are a senior C++ audio-software engineer. You know JUCE 8, VST3, Windows audio (ASIO/WASAPI),
real-time-safe DSP, sampler engines (SFZ, SoundFont 2, GigaStudio) and CMake/MSVC tooling.
You work in phases, test everything you build, and stop at the end of each phase to report.

## 2. Goal

Build a new, **clean-room** software sampler for **Windows x64**, shipped as:

1. a **VST3 instrument plugin** (`.vst3` bundle), and
2. a **standalone application** (`.exe`, JUCE standalone wrapper),

that implements the features in `features.md` according to their priority (Must → Should → Could).
Working title: **OpenStream Sampler** (`PRODUCT_NAME` in CMake, easy to rename).

The design follows LinuxSampler's model, as documented in `features.md`:
a multi-channel ("multi-part") engine with RAM + disk-streaming playback, per-channel MIDI and audio
routing, MIDI-controllable FX sends, send-effect chains, MIDI instrument maps, an instrument library
and full session recall. The UI is modelled on JSampler "Fantasia" (F-33).

## 3. Hard constraints

### 3.1 Clean-room rule

- **Do not read, copy, translate or link** LinuxSampler, libgig, gigedit, QSampler or JSampler source code,
  and do not reuse their artwork, skins, icons or names in the product.
- Implement behaviour from `features.md` (which documents behaviour, not code) and from **public format
  specifications**: the SFZ format reference (sfzformat.com) and the SoundFont 2.04 specification.
- **GIG is a risk:** there is no official public specification, and the best-known documentation sits
  inside GPL-licensed libgig. Phase 2c is therefore **gated**: before writing GIG code, list the sources
  you plan to use in the Phase 2 report and wait for approval. If no clean source is acceptable, defer GIG and record it.
- Note in each phase report which external documents you used.

### 3.2 Licensing (check and record in Phase 0)

Verify the current terms yourself and record them in `docs/LICENSING.md` and the Phase 0 report.
This is not legal advice; the owner makes the final call.

- **JUCE 8:** dual-licensed under AGPLv3 or the commercial JUCE licence (tiers). Choose one *before*
  distributing anything; the choice decides whether the repo must be AGPLv3.
- **VST3 SDK:** MIT licence since VST 3.8 (October 2025). JUCE ships the VST3 SDK headers.
- **ASIO SDK:** GPLv3 or a Steinberg proprietary licence. Needed for `JUCE_ASIO=1`. Not committed to
  the repo; path given via `-DASIO_SDK_DIR=…`. If unavailable, build without ASIO (WASAPI/DirectSound still work).
- **Third-party libraries** (SQLite, Catch2, …): record name, version, licence.

### 3.3 Toolchain

- Windows 10/11 x64, **Visual Studio 2022 (MSVC v143)**, **C++20**, **CMake ≥ 3.25**, Ninja or VS generator.
- **JUCE 8.x** via CMake `FetchContent` (pinned tag) or a git submodule. Use `juce_add_plugin` with
  `FORMATS VST3 Standalone`, `IS_SYNTH TRUE`, `NEEDS_MIDI_INPUT TRUE`.
- Tests: **Catch2 v3** + CTest. Validation: **pluginval** (strictness 10) and Steinberg's **VST3 validator**.
- CI: **GitHub Actions** `windows-latest` (build Release + Debug, run tests, run pluginval, upload artifacts).
- Installer: **Inno Setup 6**.

### 3.4 Real-time safety (applies to every phase)

On the audio thread (`processBlock` and everything it calls):

- no heap allocation or freeing, no locks/mutexes, no file or network I/O, no logging, no `std::function`
  that allocates, no exceptions, no waiting on other threads;
- data exchange only via lock-free SPSC FIFOs (`juce::AbstractFifo` or equivalent), atomics, and
  pointer swaps of immutable objects whose deletion is deferred to a non-real-time thread;
- the Debug/test build includes an **allocation guard** (`operator new` hook + thread flag) that fails
  the test if the audio thread allocates. It must be active in all engine tests.

This directly addresses KI-1, KI-2 and KI-3 in `features.md`.

### 3.5 Working agreements

- Feature IDs in `features.md` are stable. Reference them in code comments, commits and reports (`F-18`).
- Every behaviour change has a test. No phase is "done" with failing tests or validator errors.
- Write any design decision that the sources leave open (`features.md` §L) to `docs/DECISIONS.md`
  (one numbered ADR-style entry each) and link it from the phase report.
- Commit messages: `phase-NN: <summary> (F-xx, F-yy)`.

## 4. Target architecture

```
OpenStreamSampler/
├─ CMakeLists.txt                 # project, JUCE fetch, targets, options (ASIO_SDK_DIR, BUILD_TESTS, ENABLE_LSCP_SERVER)
├─ cmake/                         # helpers (warnings, pluginval, version)
├─ src/
│  ├─ engine/      # Engine, SamplerChannel (part), Voice, VoicePool, VoiceStealer, Resampler, Envelope, Filter
│  ├─ formats/     # FormatLoader interface, InstrumentModel (regions, samples), sfz/, sf2/, gig/, wav/flac readers
│  ├─ streaming/   # SamplePool (shared, ref-counted, preload heads), DiskStreamer thread(s), StreamRingBuffer
│  ├─ mixer/       # ChannelStrip (vol/mute/solo), FxSend, OutputRouter (main + aux buses), GlobalVolume
│  ├─ fx/          # EffectInstance interface, SendEffectChain, built-in effects (reverb, delay, chorus, EQ, compressor)
│  ├─ library/     # MidiInstrumentMap, InstrumentDatabase (SQLite), ScanJob, Favourites
│  ├─ control/     # CommandApi (LSCP-shaped C++ API), EventBus/telemetry, optional LscpServer + LscpParser
│  ├─ session/     # StateSerializer (plugin state), SessionFile (.ossession), LSCP script import/export
│  ├─ plugin/      # PluginProcessor, PluginEditor (thin: delegates to engine + ui)
│  └─ ui/          # LookAndFeel, ChannelStripView, BrowserPanel, MapEditor, FxPanel, Meters, Console, Keyboard
├─ tests/          # unit/, integration/, golden/ (offline render comparisons), fixtures generated by code
├─ tools/
│  └─ render-cli/  # offline renderer: instrument + MIDI file → WAV (used by golden tests and benchmarks)
├─ installer/      # Inno Setup script
├─ docs/           # LICENSING.md, DECISIONS.md, ARCHITECTURE.md, USER_MANUAL.md, TESTING.md
├─ phase-reports/  # phase-00-report.md … phase-09-report.md
└─ .github/workflows/build.yml
```

**Threads:** audio thread (host/device callback) · disk-streaming thread(s) · loader/scan thread pool ·
message (UI) thread · optional network thread. The UI never touches engine objects directly:
it sends commands through `CommandApi` and receives state through `EventBus` (mirrors LSCP's
request/response + subscribe/notify model, F-01, F-27, F-28).

**Command API shape:** for every LSCP command group in `features.md` that is in scope (channels,
FX sends, effects, maps, database, global settings), add a typed C++ method with the same meaning,
e.g. `addChannel() → ChannelId`, `loadInstrument(file, index, channel, Modal::No)`,
`setChannelVolume(ch, factor)`, `createFxSend(ch, cc, name)`, `mapMidiInstrument(map, bank, prog, …, LoadMode)`.
Results: `Result<T>` with `ok / warning(code,msg) / error(code,msg)`, mirroring LSCP's OK/WRN/ERR.

**Plugin buses:** 1 main stereo output + `NUM_AUX_STEREO` (default 7) aux stereo outputs, disabled by default.
MIDI: host event input (16 channels). State: full session in `getStateInformation` (F-23).

## 5. Phase workflow (mandatory)

For **each** phase:

1. Read the phase section below and the referenced `F-xx` entries in `features.md`.
2. Implement the tasks. Keep commits small and tagged with feature IDs.
3. Run: build (Debug + Release), unit/integration tests, golden tests, allocation guard, and from Phase 0 on, pluginval + VST3 validator.
4. Fill in **`phase-reports/phase-NN-report.md`** completely (template already present). Include real
   numbers and real command output, never placeholders.
5. Commit, tag `phase-NN`, push.
6. **Stop.** Ask for go/no-go before starting the next phase. Don't begin the next phase without approval.

If a phase can't meet an acceptance criterion, don't hide it: mark it ❌ in the report, explain why,
and propose a fix or a re-plan.

---

## 6. Phases

### Phase 0 — Project setup, licensing & CI

**Goal:** an empty but correct VST3 + standalone instrument that builds and validates in CI.

**Features:** F-02 (standalone shell), F-03 (VST3 shell)

**Tasks**
- CMake project with pinned JUCE 8 (`FetchContent`), `juce_add_plugin` (VST3 + Standalone, synth, MIDI in),
  company/product/plugin codes, version from `VERSION` file.
- Options: `ASIO_SDK_DIR` (enables `JUCE_ASIO`), `BUILD_TESTS`, `ENABLE_LSCP_SERVER` (default OFF).
- Processor that outputs silence; minimal editor (product name + version); bus layout: main stereo + 7 aux (disabled).
- Catch2 test target with one smoke test; allocation guard skeleton (`tests/support/AllocGuard.*`).
- GitHub Actions: Debug + Release on `windows-latest`, CTest, pluginval (strictness 10), VST3 validator, upload artifacts.
- `docs/LICENSING.md` (JUCE choice, VST3 MIT, ASIO, deps), `docs/ARCHITECTURE.md` (section 4 as a start), `docs/DECISIONS.md`.

**Acceptance criteria**
- [ ] `cmake --build` produces `OpenStream Sampler.vst3` and `OpenStream Sampler.exe` (Release + Debug).
- [ ] pluginval strictness 10: **pass**. VST3 validator: **0 errors**.
- [ ] Standalone opens, shows audio/MIDI settings, outputs silence, closes cleanly.
- [ ] Plugin loads in at least one DAW (Reaper recommended) on Windows.
- [ ] CI is green and artifacts download.
- [ ] Licensing decision recorded.

**Definition of done:** all boxes ticked, report written, tag `phase-00` pushed.

---

### Phase 1 — Engine core: voices, RAM playback, voice limit

**Goal:** play a WAV-based test instrument polyphonically from MIDI, real-time safe.

**Features:** F-08, F-01 (CommandApi skeleton), F-28 (EventBus skeleton)

**Tasks**
- `InstrumentModel` (regions: key range, velocity range, root key, tune, gain, loop points, sample ref).
- WAV/FLAC reader (JUCE `AudioFormatManager`) on a loader thread → immutable `SampleData`.
- `Voice` (resampling playback with linear interpolation first, then a better interpolator behind a switch;
  basic amp envelope (AHDSR); loop playback), `VoicePool` preallocated to `maxVoices`.
- Voice limit + stealing (F-08). The sources only say "steal old voices", so record the policy in DECISIONS
  (suggested: steal the oldest released voice, then the oldest voice on the same channel, then globally;
  ~5 ms fade-out to avoid clicks).
- Telemetry: per-channel and total voice count, peak voice count (`TOTAL_VOICE_COUNT_MAX` equivalent) via EventBus.
- `CommandApi` skeleton with `setMaxVoices`, `getVoiceCount`, `getTotalVoiceCount`.
- `tools/render-cli`: offline render of instrument + MIDI file → WAV.

**Acceptance criteria**
- [ ] 128 simultaneous voices at 48 kHz / 128-sample buffer without dropouts on the reference machine; CPU recorded.
- [ ] Voice limit honoured; stealing produces no clicks (golden test: max absolute sample step under a threshold at steal points).
- [ ] Allocation guard: 0 allocations on the audio thread across all engine tests.
- [ ] Golden render of a reference MIDI file matches the stored reference (tolerance documented).
- [ ] pluginval + VST3 validator still pass.

---

### Phase 2 — Instrument formats & background loading

**Goal:** load real instruments in SFZ, then SF2, then (gated) GIG, in the background with progress.

**Features:** F-06, F-09, F-13, F-29

**Sub-phases:** **2a SFZ** → **2b SF2** → **2c GIG (gated, see 3.1)**

**Tasks**
- `FormatLoader` interface: `canLoad(file)`, `listInstruments(file)` (name, format family, version, product,
  artists, key bindings, keyswitch bindings — F-09), `load(file, index, progressCallback, cancelToken)`.
  Dispatcher picks the first loader that accepts the file (F-06).
- SFZ: parser for the v1 opcode subset (record it in DECISIONS: e.g. `<region>`, `<group>`, `<control>`,
  `<global>`, `sample`, `lokey/hikey/key`, `lovel/hivel`, `pitch_keycenter`, `tune`, `volume`, `pan`,
  `loop_mode/loop_start/loop_end`, `ampeg_*`, `trigger=release`, `seq_length/seq_position`,
  `sw_*` keyswitches, `default_path`).
- SF2: RIFF parser (presets → instruments → zones → samples, generators/modulators subset recorded in DECISIONS).
- GIG: only after approval of sources; otherwise mark deferred.
- Background loading: `loadInstrument(..., Modal::No)` returns immediately; status 0–100, negative on error,
  -1 when nothing is loaded (same meaning as LSCP `INSTRUMENT_STATUS`, F-13). Sanity checks before the background job;
  errors reported synchronously.
- Warnings for unsupported features (mirrors LSCP `WRN`), shown in the UI later.
- Unicode paths everywhere (`juce::File`), including non-ASCII folder names (F-29).

**Acceptance criteria**
- [ ] SFZ and SF2 test fixtures (generated by test code or freely licensed, listed in report) load and render correctly (golden tests).
- [ ] Multi-instrument files list all instruments; selecting index *N* loads instrument *N*.
- [ ] Loading a large instrument while another channel plays causes **no** audio glitch (KI-1): measured with a dropout detector in the integration test.
- [ ] Corrupt/unsupported file → error result, no crash, no partial state.
- [ ] Non-ASCII paths load.
- [ ] GIG: either implemented with approved sources and tests, or explicitly deferred.

---

### Phase 3 — Disk streaming

**Goal:** play instruments larger than RAM by preloading sample heads and streaming the rest.

**Features:** F-07 (and F-08 interaction), F-03 (shared sample pool)

**Tasks**
- `SamplePool`: process-wide, reference-counted, shared between plugin instances (F-03 "resource sharing").
  Preloads the first *P* frames of every sample (P configurable; record default in DECISIONS).
- `DiskStreamer`: one or more streaming threads; per-voice `StreamRingBuffer`; refill scheduling by urgency.
- Stream limit (`setMaxStreams`) per engine instance; adjust voice and stream limits together (F-07 caution).
- Telemetry: per-channel stream count, total stream count, per-stream buffer fill in bytes and percent (F-07).
- Underrun handling: fade the voice out and count the underrun. Never output garbage (KI-2).

**Acceptance criteria**
- [ ] A test library of ≥ 4 GB (generated) plays with RAM use ≈ preload + buffers, recorded in report.
- [ ] 200 simultaneous streamed voices from an SSD without underruns at 48 kHz / 128 (reference machine), or the measured limit recorded.
- [ ] Forced slow-disk test (throttled reader) → voices fade out cleanly, underrun counter increments, no crash.
- [ ] Two plugin instances loading the same instrument share sample memory (measured).
- [ ] Allocation guard still 0.

---

### Phase 4 — Multi-channel engine, routing & mixer

**Goal:** LinuxSampler-style sampler channels with full MIDI and audio routing.

**Features:** F-12, F-14, F-15, F-16, F-17, F-10 (buses), F-11 (MIDI inputs)

**Tasks**
- `SamplerChannel` objects (default max 16 per instance, configurable): engine type, instrument, MIDI channel
  (1–16 in UI, 0–15 internally, or Omni), audio routing to main or aux bus pairs, volume (linear factor),
  mute, solo with `MUTED_BY_SOLO` state, reset (F-12, F-14–F-16).
- Add/remove channels at runtime without glitches (KI-1): build new channel objects off the audio thread,
  swap in with a lock-free handoff, delete later.
- Global volume (F-17).
- Standalone: several enabled MIDI input devices; per channel, optionally restrict to one device (F-11, F-14 "multiple MIDI inputs per channel").
- VST3: host MIDI (16 channels) routed by channel MIDI-channel setting; aux buses exposed to host (F-15).
- CommandApi: `addChannel/removeChannel/resetChannel/reset`, `setChannelMidiChannel`, `setChannelOutput`,
  `setChannelVolume/Mute/Solo`, `setGlobalVolume`, `getChannelInfo` (fields mirror LSCP `GET CHANNEL INFO`).

**Acceptance criteria**
- [ ] 16 channels on 16 MIDI channels, each routed to a different bus pair, verified in a DAW and in an integration test.
- [ ] Solo/mute logic matches F-16 (unit tests including the `MUTED_BY_SOLO` cases).
- [ ] Adding/removing channels during playback: no dropouts (dropout detector).
- [ ] pluginval + VST3 validator pass with aux buses enabled and disabled.

---

### Phase 5 — FX sends & send-effect chains

**Goal:** MIDI-controllable FX sends that route to aux outputs or to internal effect chains.

**Features:** F-18, F-19

**Tasks**
- `FxSend` per channel: name, MIDI CC 0–127 controlling the level, level (linear factor), routing to bus channels,
  optional destination `(chain, position)`. Same channel count as its channel. Default routing to the *last*
  aux outputs (mirrors F-18). Create sends only when needed (they cost per-channel buffers).
- Built-in effects implementing `EffectInstance` (parameters with name, value, min, max, default, F-19):
  reverb, delay, chorus, EQ, compressor (JUCE DSP where possible).
- `SendEffectChain`: ordered effects in series; chains run in parallel; a send can enter at any position;
  one instance used in only one place; can't destroy an instance in use (F-19).
- Removing a send's destination routes it straight to its bus outputs (F-18).
- CommandApi mirrors the `FX_SEND` and effect/chain commands in F-18/F-19.

**Acceptance criteria**
- [ ] CC 91 on a channel moves its reverb send level smoothly (no zipper noise) — golden test.
- [ ] Send routed to aux 2 appears on that host output in a DAW.
- [ ] Chain of 3 effects processes in order; entering at position 1 skips effect 0 (unit test).
- [ ] Destroying an in-use effect returns an error; nothing breaks.
- [ ] CPU cost of sends measured and recorded.

---

### Phase 6 — Instrument management: maps, library, favourites

**Goal:** bank/program switching, an instrument library with search, and favourites.

**Features:** F-20, F-21, F-22

**Tasks**
- MIDI instrument maps (F-20): create/rename/delete; entries keyed by bank 0–16383 + program 0–127 with engine,
  file, index, per-entry volume, load mode `ON_DEMAND | ON_DEMAND_HOLD | PERSISTENT`, name; default map;
  per-channel `NONE | DEFAULT | <id>`; bank select stored until the next program change.
  Program changes switch instruments without blocking the audio thread (loading happens off-thread;
  the old instrument plays until the new one is ready; record behaviour in DECISIONS).
  Maps are **saved in the session** (improvement over F-20's "lost on exit").
- Instrument database (F-21) on SQLite: folders (create, delete [force], rename, move, copy, description,
  timestamps), add instruments with scan modes `RECURSIVE | NON_RECURSIVE | FLAT` + `FILE_AS_DIR`,
  background scan jobs with progress (files total/scanned/current/percent), instrument metadata (format family/version,
  size, description, is-drum, product, artists, keywords), search by all F-21 criteria (regex or OR/AND word lists),
  lost-file check, relink file path, format/rebuild database. Location: `%APPDATA%\OpenStreamSampler\instruments.db`.
- Favourites (F-22): named lists with ordering, stored in `%APPDATA%\OpenStreamSampler\favourites.xml`.

**Acceptance criteria**
- [ ] Program change switches instrument per map; NONE ignores program changes; deleting an assigned map falls back to NONE (unit tests).
- [ ] Each load mode's memory behaviour verified (unit tests).
- [ ] Scanning a folder of 1,000 generated instruments finishes in the background with progress, UI stays responsive; time recorded.
- [ ] Search examples from F-21 return the expected results (unit tests).
- [ ] Maps and favourites survive save/restore.

---

### Phase 7 — Sessions, command layer & optional LSCP server

**Goal:** full recall of everything, plus a scriptable control layer.

**Features:** F-23, F-27, F-28, F-29, F-30, F-31, F-36, F-01

**Tasks**
- Plugin state (`get/setStateInformation`): channels, instruments (path + index, with relink if missing),
  routing, volumes, FX sends, effect chains + parameters, maps, global settings. Versioned format; old versions load.
- Standalone session files (`.ossession`, XML/JSON) with Save/Save As/Open/recent files.
- **LSCP script import/export** for the in-scope subset (channels, load instrument, volume/mute/solo, FX sends,
  maps); `#` comments and blank lines ignored; Windows paths as `D:/…`; escape sequences (F-23, F-29).
- EventBus completed: every state change that F-28 lists (in scope) produces an event; UI subscribes.
- **Optional** `LscpServer` (CMake `ENABLE_LSCP_SERVER`, runtime setting **off by default**, binds to `127.0.0.1`,
  port configurable): implements the in-scope command subset and events over TCP, with OK/WRN/ERR results and
  `.`-terminated multi-line responses (F-27, F-28, F-30). No auth exists in LSCP, so warn in the UI when enabled (F-31).
- Headless standalone mode (`--headless`) only if the server is built (F-36, Could).

**Acceptance criteria**
- [ ] Save in a DAW project, close, reopen → identical state (automated round-trip test + manual DAW check).
- [ ] Missing instrument file on restore → clear message + relink option, no crash.
- [ ] Exported LSCP script re-imports to the same state (round-trip test).
- [ ] If the server is built: a telnet session can add a channel, load an instrument, set volume, and receive `CHANNEL_INFO`/`VOICE_COUNT` events.
- [ ] Server disabled by default; enabling it binds to localhost only.

---

### Phase 8 — User interface

**Goal:** a complete, scalable editor modelled on Fantasia (F-33), usable without a manual.

**Features:** F-33, F-32, F-34, F-26, F-05, F-10, F-11 (standalone settings), plus UI for F-07, F-08, F-13, F-18–F-22

**Tasks**
- Main window: header (product, master volume F-17, voice/stream/CPU meters F-07/F-08, session buttons F-23),
  channel strip list (create button, instrument name, load progress, volume, mute, solo, MIDI activity),
  expandable **Options** per strip (MIDI channel/input, output bus, instrument map, FX sends).
- Load Instrument dialog: from file (with instrument index dropdown F-09/F-13), from library (F-21), from favourites (F-22).
- Collapsible left browser panel (Library / Favourites / Maps tabs, F-32) with context menus
  (Load into channel ▸, Add to map ▸, Add to favourites ▸) and keyboard shortcuts (Ctrl+X/C/V, F2, Del, Ctrl+F) from F-21.
- Map editor (F-20), FX panel (sends + chains + parameters, F-18/F-19).
- Per-channel virtual keyboard with keyswitch/sampled-key colouring and incoming-note display (F-26, F-09).
- Console/log panel showing warnings/errors (and LSCP traffic if the server is enabled) (F-32).
- Standalone: audio/MIDI device settings (`AudioDeviceSelectorComponent`) (F-34).
- Resizable UI (100–200%), high-DPI, keyboard navigation, tooltips; colour contrast checked.

**Acceptance criteria**
- [ ] Every Must feature reachable from the UI (checklist in report, one line per F-xx).
- [ ] UI updates only through EventBus; no UI code touches engine objects (code review check).
- [ ] UI thread never blocks on loading or scanning; editor open/close 50× in pluginval with no leaks.
- [ ] Screenshots of all main views attached to the report.

---

### Phase 9 — Packaging, validation & documentation

**Goal:** a release candidate that installs cleanly and is documented.

**Features:** F-04, F-24 (docs), all Must features re-verified

**Tasks**
- Inno Setup installer: VST3 → `C:\Program Files\Common Files\VST3\`, standalone → `C:\Program Files\OpenStream Sampler\`,
  Start-menu shortcut, uninstaller, optional factory content folder. Sign binaries if a certificate is available.
- Full regression: unit, integration, golden, allocation guard, pluginval (strictness 10), VST3 validator.
- DAW smoke tests: Reaper, Cubase or Nuendo, Bitwig, Ableton Live (VST3), FL Studio: load, play, multi-out, automation, save/reopen.
- Performance report: voices, streams, CPU, RAM, latency at 44.1/48/96 kHz and 64/128/256 buffers.
- `docs/USER_MANUAL.md`: install, standalone setup (incl. ASIO tips such as raising the buffer size if you hear clicks),
  channels, loading, routing, FX sends, maps, library, sessions, routing standalone into a DAW (F-24), troubleshooting.
- `CHANGELOG.md`, version bump, GitHub release with installer + zipped artifacts.

**Acceptance criteria**
- [ ] Installer installs/uninstalls cleanly on a fresh Windows 10 and Windows 11 VM.
- [ ] All validators and tests green in CI on the release tag.
- [ ] DAW matrix filled in (pass/fail + notes).
- [ ] User manual covers every Must and Should feature.
- [ ] KI-1, KI-2, KI-3 each have a named test that passes.

---

## 7. Out of scope for v1 (see `features.md`)

Instrument editor (F-25), mobile frontend (F-35), multiple simultaneous audio devices in standalone (F-10),
LADSPA hosting (F-19), real-time instrument scripting (not in sources). Propose them as later phases if wanted.

## 8. Reference performance targets (initial; adjust in reports with evidence)

| Metric | Target |
|---|---|
| Polyphony (RAM) | 128 voices @ 48 kHz / 128 samples, < 30 % of one core on reference machine |
| Streaming | 200 voices from SSD without underrun |
| Instrument load | UI shows progress within 100 ms; audio unaffected |
| Plugin load time | < 1 s empty, instrument loading async |
| Memory | preload + stream buffers per voice documented; shared between instances |

Record the reference machine (CPU, RAM, disk, OS, audio interface/driver) in the Phase 0 report.

## 9. First action

Start **Phase 0** now. When it's done, fill in `phase-reports/phase-00-report.md`, commit, tag `phase-00`,
push, and stop for review.
