# LinuxSampler – Feature Analysis

Analysis of LinuxSampler and its frontends, written as the requirements baseline for a
clean-room JUCE 8 rebuild (Windows, VST3 + standalone .exe). See `development-prompt.md`.

## Sources

Every feature below cites one or more of these sources, by tag and section.

| Tag | Source | What it covers |
|---|---|---|
| **[SS]** | https://www.linuxsampler.org/screenshots.html | GUI overview: JSampler (JS Classic, Fantasia), QSampler, gigedit, console backend, Android |
| **[WIN]** | https://www.linuxsampler.org/windows.html | Windows HOWTO (B. Senoner, 2009): install, VST mode, standalone mode, MIDI/ASIO setup, loading, sessions, routing |
| **[JS]** | https://www.linuxsampler.org/jsampler/manual/html/jsampler.html | JSampler manual (G. Iliev, 2008): orchestras, MIDI instrument maps, instruments database (user workflows) |
| **[LSCP]** | https://www.linuxsampler.org/api/lscp-1.7.html | LinuxSampler Control Protocol 1.7 (C. Schoenebeck, 2015): engine capabilities, parameters, ranges, events |

Rules used in this document:

- **What / How / Usage** come from the sources. Anything not in the sources is marked **Unclear** or listed under *Open questions*.
- "How the user uses it" is taken from [WIN] and [JS] where they describe it. Where only [LSCP] describes a feature, the usage section describes the frontend workflow the protocol supports, and says so.
- **Priority** (Must / Should / Could / Won't-v1) and **Phase** refer to the JUCE rebuild, not to LinuxSampler.
- **LSCP** lists the related commands and events, so the rebuild's internal engine API can mirror them.

### What the sources do *not* cover

These are relevant to a sampler but are **not described** in the four sources. They are not specified here:

- Synthesis details (envelopes, filters, LFOs, velocity layers, round-robin, release triggers, crossfades). LSCP explicitly excludes synthesis parameters ([LSCP §4]). Those come from the instrument formats themselves.
- The binary layout of the GigaStudio (.gig), SoundFont 2 (.sf2) and SFZ formats.
- Real-time instrument scripting (e.g. NKSP). It is not mentioned in any of the four sources.
- gigedit's editing features beyond the [SS] caption.
- LinuxSampler's licence terms (not stated in these pages; see *Open questions*).

---

## Table of contents

- A. Architecture & platform — F-01 … F-05
- B. Engines, formats & voices — F-06 … F-09
- C. Audio & MIDI devices — F-10 … F-11
- D. Sampler channels — F-12 … F-17
- E. Effects — F-18 … F-19
- F. Instrument management — F-20 … F-22
- G. Sessions, routing & editing — F-23 … F-26
- H. Control protocol (LSCP) — F-27 … F-31
- I. Frontend UI — F-32 … F-36
- J. Known issues (from the sources)
- K. Feature matrix
- L. Open questions

---

## A. Architecture & platform

### F-01 Client/server architecture (engine separate from GUI)

- **What it does:** The sampling engine (server/backend) runs on its own, separate from the GUI (client/frontend). The two can run on one machine or on different machines over a network.
- **How it works:** The backend is a console application. Frontends talk to it over TCP using LSCP, an ASCII, line-based (CRLF) request/response protocol with an optional subscribe/notify channel ([LSCP §5]). One port accepts multiple connections; every connection supports the full protocol ([LSCP §5.2]). JSampler is split into a *core* (LSCP processing, event handling, data models) and pluggable *views* (GUIs), so the same core can drive different GUIs, including remote devices with different screens ([JS ch.1]).
- **How the user uses it:** In standalone mode the user first starts the backend (a black console window opens, with no UI), then starts a frontend that connects to it ([WIN §4.2]). In VST mode the plugin starts the engine and the Fantasia GUI automatically ([WIN §4.1]).
- **Source:** [WIN §1, §4.2], [LSCP §3, §5], [JS ch.1 "What is JSampler?"], [SS] (console screenshot)
- **LSCP:** all; connection: `SUBSCRIBE`, `UNSUBSCRIBE`, `SET ECHO`, `QUIT`
- **Priority:** Must (as an *internal* separation: engine ↔ command API ↔ UI). Network control: Could (see F-27).
- **Rebuild note:** In a VST3 plugin, the engine and editor live in one process. Keep the separation as a C++ command/event API, so the UI never touches engine state directly.

### F-02 Windows standalone mode (MME MIDI in, ASIO audio out)

- **What it does:** Runs the sampler without a host. MIDI comes in through Windows MME; audio goes out through ASIO.
- **How it works:** Standalone uses the Windows Multimedia Extensions (MME) for MIDI input and ASIO for audio output. On Windows, ASIO is the only supported audio output driver model, chosen for reliable low latency ([WIN §1, §4.2.2]). Consumer cards without ASIO drivers can use ASIO4ALL ([WIN §2]).
- **How the user uses it:** Start → LinuxSampler → "LinuxSampler (backend)", then Start → LinuxSampler → "JSampler 'Fantasia' (frontend)" (takes about 20 s to appear). Then create a MIDI device and an audio device (F-10, F-11), create a channel and load an instrument (F-12, F-13) ([WIN §4.2]).
- **Source:** [WIN §1, §2, §4.2]
- **LSCP:** `CREATE AUDIO_OUTPUT_DEVICE ASIO …`, `CREATE MIDI_INPUT_DEVICE MME …` (driver names per [WIN] screenshots/text: "MIDI Device 0 MME", "AUDIO DEVICE 0 (ASIO)")
- **Priority:** Must
- **Rebuild note:** JUCE's standalone wrapper and `AudioDeviceManager` give ASIO/WASAPI/DirectSound audio and Windows MIDI input. ASIO needs the Steinberg ASIO SDK (see `development-prompt.md`, licensing).

### F-03 VST instrument plugin mode with a shared engine

- **What it does:** Loads as a VSTi in any VST-compatible sequencer.
- **How it works:** "Intelligent resource sharing": one LinuxSampler engine serves multiple VST instances, for better performance and memory use. The plugin sets up MIDI and audio ports itself ([WIN §1, §4.1]).
- **How the user uses it:** Find the VST folder (registry key `Software\VST\VSTPluginsPath`, otherwise `C:\Program Files\Steinberg\VstPlugins`), which contains `LinuxSampler.dll`. Add that path to the sequencer, rescan (or restart), insert the plugin; Fantasia opens after a short delay. Don't start the standalone backend at the same time, and don't create MIDI/audio devices in the GUI in VST mode, because the plugin does it automatically ([WIN §4.1]).
- **Source:** [WIN §1, §4.1]
- **LSCP:** n/a (the plugin creates its devices internally)
- **Priority:** Must (VST3 instead of VST2). Shared engine across instances: Should (sample-cache sharing between instances).
- **Rebuild note:** VST3 bundles go in `C:\Program Files\Common Files\VST3`. Share loaded sample data between plugin instances through a process-wide, reference-counted sample pool, not a shared voice engine.

### F-04 Windows installer & requirements

- **What it does:** Installs the backend (`linuxsampler.exe`), the GUI client(s) and the VST plugin (`LinuxSampler.dll`) from one self-extracting .exe.
- **How it works:** The installer checks for required components (Java Runtime 6 for JSampler) and downloads them if missing. For offline installs: install the JRE first, then the LinuxSampler setup, or the installer will try to download missing parts. Requirements: Pentium/recent AMD, Windows 2000–7, JRE 6, ASIO-capable sound card ([WIN §2, §3]).
- **How the user uses it:** Download → run → follow the wizard. Offline: download JRE + installer on another machine, transfer them, install in that order ([WIN §3.a, §3.b]).
- **Source:** [WIN §1, §2, §3]
- **Priority:** Must (installer). The Java dependency doesn't apply (JUCE is native).

### F-05 Multiple GUI frontends

- **What it does:** Several frontends can control the same engine:
  - **QSampler:** lightweight Qt4 GUI with native widgets ([WIN §1], [SS]).
  - **JSampler "Fantasia":** Java, modern skin-based view; per [WIN], JSampler implements *all* engine functionality and uses about 30 MB more RAM than QSampler, with a slower startup ([WIN §1], [JS ch.1]).
  - **JS Classic:** standard JSampler GUI that controls all features, plus extras that automate common configurations ([JS ch.1]).
  - **JS Classic on Android:** swipe between channel lanes and between sampler channels ([SS]).
- **How it works:** All frontends speak LSCP. Driver parameters are discovered at runtime, so frontends work with future drivers without updates ([SS] QSampler device dialog caption, [LSCP §6.2]).
- **How the user uses it:** Pick a frontend from the Start menu or run `java -jar JS_Classic-0.8a.jar` / `javaw -jar` shortcut on Windows ([JS ch.3]).
- **Source:** [SS], [WIN §1], [JS ch.1, ch.3]
- **Priority:** Must: one built-in JUCE editor. Could: optional remote control (F-27).

---

## B. Engines, formats & voices

### F-06 Sampler engines (gig, sfz, sf2)

- **What it does:** Each sampler channel runs one *engine* specialised for a format: GigaSampler (`gig`), SFZ (`sfz`) and SoundFont (`sf2`).
- **How it works:** Engines are listed at runtime (`LIST AVAILABLE_ENGINES` → `'gig','sfz','sf2'`, with descriptions "GigaSampler Format Engine", "SFZ Format Engine", "SoundFont Format Engine"). `LOAD ENGINE` should be sent after `ADD CHANNEL` and before other commands on that channel ([LSCP §6.4.2, §6.4.8, §6.4.9]). Engine names may use letters, digits and underscores ([LSCP §6.4.8]). For file queries the sampler asks each engine whether it supports a file and uses the first that says yes ([LSCP §6.10]).
- **How the user uses it:** Usually implicit: the frontend picks the engine when the user loads an instrument. The first Windows release only supported GIG files ([WIN §4.3]).
- **Source:** [LSCP §3, §6.4.2, §6.4.7–6.4.9, §6.10], [WIN §4.3]
- **LSCP:** `GET AVAILABLE_ENGINES`, `LIST AVAILABLE_ENGINES`, `GET ENGINE INFO <name>` (DESCRIPTION, VERSION), `LOAD ENGINE <name> <chan>`
- **Priority:** Must (SFZ, SF2, GIG; order set in the dev prompt).
- **Rebuild note:** Use a `FormatLoader` interface (`canLoad(file)`, `listInstruments`, `load`) and choose the first loader that accepts the file.

### F-07 RAM playback + disk streaming

- **What it does:** Plays samples from RAM and also streams them straight from disk, so very large libraries can be used.
- **How it works:** [LSCP §3] describes LinuxSampler as playing samples from RAM *and* streaming from disk. Each engine instance has a maximum number of disk streams, and every stream allocates a buffer, so more streams means more RAM ([LSCP §6.6.10]). The limit is passed to every engine instance, so the system-wide total can be limit × number of engines ([LSCP §6.6.11]). Engines that don't stream report "NA" ([LSCP §6.4.12]). Buffer fill can be read per stream, in bytes or percent, as `[streamID]value` pairs in no particular order ([LSCP §6.4.13]). Disk overload produces audible noise ([WIN §7]).
- **How the user uses it:** Indirectly: the user watches the stream count and buffer fill meters in the frontend and raises or lowers the stream limit (adjusting the voice limit along with it) ([LSCP §6.6.9 caution]).
- **Source:** [LSCP §3, §6.4.12, §6.4.13, §6.6.3, §6.6.10, §6.6.11, §8.9, §8.10, §8.15], [WIN §7]
- **LSCP:** `GET CHANNEL STREAM_COUNT`, `GET CHANNEL BUFFER_FILL BYTES|PERCENTAGE`, `GET TOTAL_STREAM_COUNT`, `GET/SET STREAMS`; events `STREAM_COUNT`, `BUFFER_FILL`, `TOTAL_STREAM_COUNT`, `GLOBAL_INFO:STREAMS`
- **Priority:** Must
- **Unclear:** preload size, buffer sizes and refill strategy are not in the sources.

### F-08 Voice management: voice limit & voice stealing

- **What it does:** Caps how many voices play at once; when new notes would go over the cap, the oldest voices are stolen.
- **How it works:** `SET VOICES <n>` (n > 0) is passed to every engine instance, so the system total can be n × engines. One note can trigger more than one voice, depending on the instrument. The voice and stream limits should be adjusted together ([LSCP §6.6.8, §6.6.9]). Voice counts can be read per channel, total, and the peak (`TOTAL_VOICE_COUNT_MAX`) ([LSCP §6.4.11, §6.6.1, §6.6.2]). CPU overload produces noise ([WIN §7]).
- **How the user uses it:** Sets the global voice limit in the frontend's settings and watches the voice-count display per channel.
- **Source:** [LSCP §6.4.11, §6.6.1, §6.6.2, §6.6.8, §6.6.9, §8.8, §8.14], [WIN §7]
- **LSCP:** `GET CHANNEL VOICE_COUNT`, `GET TOTAL_VOICE_COUNT`, `GET TOTAL_VOICE_COUNT_MAX`, `GET/SET VOICES`; events `VOICE_COUNT`, `TOTAL_VOICE_COUNT`, `GLOBAL_INFO:VOICES`
- **Priority:** Must
- **Unclear:** which voice is stolen first beyond "old voices", and how stolen voices fade out.

### F-09 Instrument file inspection

- **What it does:** Lists the instruments inside a file and shows details for each one, including from a remote machine.
- **How it works:** `GET FILE INSTRUMENTS`, `LIST FILE INSTRUMENTS`, `GET FILE INSTRUMENT INFO` ask the first engine that supports the file. Info fields: NAME, FORMAT_FAMILY (e.g. `GIG`), FORMAT_VERSION, PRODUCT, ARTISTS, KEY_BINDINGS (keys 0..127 that have samples), KEYSWITCH_BINDINGS (keyswitch keys 0..127) ([LSCP §6.10]).
- **How the user uses it:** In the Load Instrument dialog, the user picks a file and then picks from the **Instrument index** dropdown, which lists that file's instruments ([WIN §4.3]). Key bindings let a frontend colour the virtual keyboard (sampled keys vs keyswitches); inferred from the fields, not described in [WIN]/[JS].
- **Source:** [LSCP §6.10.1–6.10.3], [WIN §4.3]
- **LSCP:** `GET FILE INSTRUMENTS '<file>'`, `LIST FILE INSTRUMENTS '<file>'`, `GET FILE INSTRUMENT INFO '<file>' <id>`
- **Priority:** Must (multi-instrument files, keyboard colouring: Should)

---

## C. Audio & MIDI devices

### F-10 Audio output devices (runtime-discovered driver parameters)

- **What it does:** The sampler can use several audio drivers, and several instances ("devices") of one driver, at the same time, e.g. two sound cards ([LSCP §6.2], [SS]).
- **How it works:**
  - Drivers are listed at runtime; each has DESCRIPTION, VERSION and PARAMETERS. All audio drivers offer at least `CHANNELS`, `SAMPLERATE`, `ACTIVE` ([LSCP §6.2.3]).
  - Each parameter is described by TYPE (BOOL/INT/FLOAT/STRING), DESCRIPTION, MANDATORY, FIX (can't change after creation), MULTIPLICITY, DEPENDS (e.g. samplerate depends on card), DEFAULT, RANGE_MIN/MAX, POSSIBILITIES ([LSCP §6.2.4]). Frontends build their dialogs from this, so they work with future drivers ([SS] QSampler caption).
  - `CREATE AUDIO_OUTPUT_DEVICE <driver> key=val …` returns `OK[id]`, or `WRN[id]` when it falls back (e.g. unsupported sample rate) ([LSCP §5.1.1, §6.2.5]).
  - Audio channels can be *mix channels*: virtual channels mixed into a real channel, for engines that need more outputs than the hardware has ([LSCP §6.2.11]).
  - `ACTIVE=false` silences the device and stops rendering for the channels connected to it ([LSCP §6.2.9]).
- **How the user uses it (Windows, ASIO):** In Fantasia's **Audio Devices** tab, click the left round button → the creation dialog shows **CARD** (default: first card), **CHANNELS** (1..max; leave at max), **FRAGMENTSIZE** (ASIO buffer in samples; raise it if you hear clicks; powers of 2 like 256/512/1024), **SAMPLERATE** → **Create** → "AUDIO DEVICE 0 (ASIO)" appears ([WIN §4.2.2]). QSampler has an equivalent device-management dialog for creating/destroying devices and editing device and channel parameters ([SS]).
- **Source:** [LSCP §6.2.1–6.2.13, §8.1, §8.2], [WIN §4.2.2], [SS]
- **LSCP:** `GET/LIST AVAILABLE_AUDIO_OUTPUT_DRIVERS`, `GET AUDIO_OUTPUT_DRIVER INFO`, `GET AUDIO_OUTPUT_DRIVER_PARAMETER INFO`, `CREATE/DESTROY AUDIO_OUTPUT_DEVICE`, `GET AUDIO_OUTPUT_DEVICES`, `LIST AUDIO_OUTPUT_DEVICES`, `GET AUDIO_OUTPUT_DEVICE INFO`, `SET AUDIO_OUTPUT_DEVICE_PARAMETER`, `GET AUDIO_OUTPUT_CHANNEL INFO`, `GET AUDIO_OUTPUT_CHANNEL_PARAMETER INFO`, `SET AUDIO_OUTPUT_CHANNEL_PARAMETER`; events `AUDIO_OUTPUT_DEVICE_COUNT`, `AUDIO_OUTPUT_DEVICE_INFO`
- **Priority:** Must for standalone (one device via JUCE's audio settings). Multiple simultaneous devices: Won't-v1.
- **Rebuild note:** In VST3 the host owns the device. Map "audio output channels" to the plugin's output buses (main stereo + optional aux stereo pairs).

### F-11 MIDI input devices & ports

- **What it does:** Any number of MIDI input devices, each with ports, routed to any sampler channel.
- **How it works:** Same discovery model as audio (F-10): every driver has `ACTIVE`; ports have NAME plus driver-specific parameters ([LSCP §6.3]). An inactive device ignores incoming MIDI ([LSCP §6.3.9]). Under Windows MME, each MIDI device connects to exactly one MME port, so the port is always 0, and the number of MIDI ports is unlimited because you can create unlimited devices ([WIN §4.2.1, §4.3]).
- **How the user uses it:** In the **MIDI Devices** tab, click the left round button → **Create** → "MIDI Device 0 MME" appears. Click the down arrow to expand it, see "Port 0", then click the field left of PORT and pick the Windows MIDI port from the dropdown. Repeat for more inputs ([WIN §4.2.1]).
- **Source:** [LSCP §6.3.1–6.3.13, §8.3, §8.4, §8.7], [WIN §4.2.1]
- **LSCP:** `GET/LIST AVAILABLE_MIDI_INPUT_DRIVERS`, `GET MIDI_INPUT_DRIVER INFO`, `GET MIDI_INPUT_DRIVER_PARAMETER INFO`, `CREATE/DESTROY MIDI_INPUT_DEVICE`, `GET/LIST MIDI_INPUT_DEVICES`, `GET MIDI_INPUT_DEVICE INFO`, `SET MIDI_INPUT_DEVICE_PARAMETER`, `GET MIDI_INPUT_PORT INFO`, `GET MIDI_INPUT_PORT_PARAMETER INFO`, `SET MIDI_INPUT_PORT_PARAMETER`; events `MIDI_INPUT_DEVICE_COUNT`, `MIDI_INPUT_DEVICE_INFO`, `DEVICE_MIDI`
- **Priority:** Must (standalone: several enabled MIDI inputs). In VST3, MIDI comes from the host (one event bus, 16 channels).

---

## D. Sampler channels

### F-12 Sampler channels (create, remove, reset)

- **What it does:** Virtual channels, each with one engine and one instrument, connected to any MIDI input/channel and any audio output channels ([LSCP §3]).
- **How it works:** `ADD CHANNEL` appends a channel and returns `OK[n]`; the frontend then loads an engine, an instrument and sets up I/O ([LSCP §6.4.5]). `REMOVE CHANNEL` keeps the numbers of the other channels unchanged ([LSCP §6.4.6]). `RESET CHANNEL` resets the engine, voices, disk streams and all control/status variables ([LSCP §6.4.40]). `RESET` resets the whole sampler ([LSCP §6.6.4]). `GET CHANNEL INFO` returns ENGINE_NAME, AUDIO_OUTPUT_DEVICE, AUDIO_OUTPUT_CHANNELS, AUDIO_OUTPUT_ROUTING, INSTRUMENT_FILE, INSTRUMENT_NR, INSTRUMENT_NAME, INSTRUMENT_STATUS, MIDI_INPUT_CHANNEL, VOLUME, MUTE, SOLO, MIDI_INSTRUMENT_MAP ([LSCP §6.4.10]).
- **How the user uses it:** In Fantasia's sampler channel strip pane (middle of the screen, below the volume slider), click the round button on the left to create a new channel ([WIN §4.3]).
- **Source:** [LSCP §3, §6.4.3–6.4.6, §6.4.10, §6.4.40, §6.6.4, §8.5, §8.11], [WIN §4.3]
- **LSCP:** `ADD CHANNEL`, `REMOVE CHANNEL`, `GET CHANNELS`, `LIST CHANNELS`, `GET CHANNEL INFO`, `RESET CHANNEL`, `RESET`; events `CHANNEL_COUNT`, `CHANNEL_INFO`
- **Priority:** Must (multi-part sampler, e.g. up to 16+ channels per plugin instance)
- **Known issue to avoid:** adding a channel caused noise on other playing channels ([WIN §7]).

### F-13 Instrument loading (blocking or background, with progress)

- **What it does:** Loads instrument *N* from a file into a channel. Each channel holds exactly one instrument ([LSCP §6.4.1]).
- **How it works:** `LOAD INSTRUMENT '<file>' <index> <chan>` returns once loading is done. `NON_MODAL` returns immediately and loads in the background; progress shows in `INSTRUMENT_STATUS` (0–100; negative = error; -1 = nothing loaded). Sanity checks (readable, valid format) run first and return ERR without starting the background load ([LSCP §6.4.1, §6.4.10]). Warnings report unsupported patch features (e.g. 24-bit, as in the spec's example) ([LSCP §5.1.1]). Windows paths use forward slashes with a drive letter, `D:/Sounds/My.gig`, and backslashes must be escaped ([LSCP §6.4.1, §7.1]).
- **How the user uses it:** On a channel, click **Load Instrument** → choose **Select instrument from file** and click the orange icon on the right → pick the file → **Open** → choose from **Instrument index** → **OK**. The strip shows "Loading … 90% … 100%", then the instrument name (e.g. "FreePiano") ([WIN §4.3]). Other options in the same dialog: **Select instrument from orchestra** (F-22) and loading from the instruments database (F-21) ([JS ch.5, ch.7]).
- **Source:** [LSCP §6.4.1, §6.4.10, §7.1], [WIN §4.3], [JS ch.5 "Loading Instruments"]
- **LSCP:** `LOAD INSTRUMENT [NON_MODAL] '<file>' <idx> <chan>`; event `CHANNEL_INFO` (status changes)
- **Priority:** Must (background loading with progress; audio must not glitch while loading)

### F-14 Channel MIDI routing

- **What it does:** Connects a channel to one or more MIDI input ports and a MIDI channel (1 of 16, or all).
- **How it works:** Since LSCP 1.6 a channel can have several MIDI inputs: `ADD CHANNEL MIDI_INPUT <chan> <dev> [<port>]`; `REMOVE CHANNEL MIDI_INPUT <chan> [<dev> [<port>]]` (no port = all ports of that device; no device = all inputs); `LIST CHANNEL MIDI_INPUTS` returns `{dev,port}` pairs ([LSCP §6.4.17–6.4.19]). The older single-input commands are deprecated and *replace* all connections ([LSCP §6.4.20–6.4.22]). `SET CHANNEL MIDI_INPUT_CHANNEL <chan> <0..15|ALL>` (zero-indexed in the protocol) ([LSCP §6.4.23]).
- **How the user uses it:** Click the arrow under **Options** on the left of the channel strip → set **MIDI device**, port (always 0 under MME) and **MIDI channel (1–16)** ([WIN §4.3]). The UI shows 1–16; the protocol uses 0–15.
- **Source:** [LSCP §6.4.17–6.4.23], [WIN §4.3]
- **LSCP:** `ADD/REMOVE CHANNEL MIDI_INPUT`, `LIST CHANNEL MIDI_INPUTS`, `SET CHANNEL MIDI_INPUT_CHANNEL`
- **Priority:** Must (MIDI channel / omni per part). Multiple input ports per channel: Should (standalone only).

### F-15 Channel audio routing

- **What it does:** Sends each of the channel's output channels to any channel of its audio device.
- **How it works:** `SET CHANNEL AUDIO_OUTPUT_DEVICE <chan> <dev>`; `SET CHANNEL AUDIO_OUTPUT_CHANNEL <chan> <src> <dst>`. `AUDIO_OUTPUT_ROUTING` like `0,3` means engine output 0 → device channel 0 and engine output 1 → device channel 3. The number of outputs depends on the engine *and* the loaded instrument ([LSCP §6.4.10, §6.4.14, §6.4.16]). `AUDIO_OUTPUT_TYPE` is deprecated ([LSCP §6.4.15]).
- **How the user uses it:** The same **Options** pane lets the user choose the audio output channel ([WIN §4.3]). In VST mode the outputs appear as the plugin's audio outs in the sequencer ([WIN §1, §4.5]).
- **Source:** [LSCP §6.4.10, §6.4.14–6.4.16], [WIN §1, §4.3, §4.5]
- **LSCP:** `SET CHANNEL AUDIO_OUTPUT_DEVICE`, `SET CHANNEL AUDIO_OUTPUT_CHANNEL`
- **Priority:** Must (route each part to main or an aux stereo bus)

### F-16 Channel volume, mute, solo

- **What it does:** Per-channel gain, mute and solo.
- **How it works:** `SET CHANNEL VOLUME <chan> <factor>`: a linear factor, <1.0 attenuates and >1.0 amplifies. `SET CHANNEL MUTE <chan> 0|1`, `SET CHANNEL SOLO <chan> 0|1`. MUTE reports `true`, `false`, or `MUTED_BY_SOLO` (muted because another channel is soloed; unmutes automatically when no solo is left) ([LSCP §6.4.10, §6.4.24–6.4.26]).
- **How the user uses it:** Not described step by step in [WIN] or [JS]. A frontend exposes them as a volume control and mute/solo buttons on each channel strip; the exact controls are the frontend's choice.
- **Source:** [LSCP §6.4.10, §6.4.24–6.4.26]
- **LSCP:** `SET CHANNEL VOLUME|MUTE|SOLO`
- **Priority:** Must

### F-17 Global volume

- **What it does:** One sampler-wide volume.
- **How it works:** `SET VOLUME <float>`, usually 0.0–1.0 to attenuate. Engines *should* honour it, but it's up to each engine ([LSCP §6.6.6, §6.6.7]). Changes trigger the `GLOBAL_INFO:VOLUME` event ([LSCP §8.20]).
- **How the user uses it:** Fantasia's master volume slider above the channel strips ([WIN §4.3] mentions "the volume slider").
- **Source:** [LSCP §6.6.6, §6.6.7, §8.20], [WIN §4.3]
- **LSCP:** `GET/SET VOLUME`; event `GLOBAL_INFO`
- **Priority:** Must

---

## E. Effects

### F-18 Effect sends (FX sends), MIDI-controllable

- **What it does:** Each channel can have extra send outputs whose level a MIDI CC controls. They can go to dedicated audio outputs (e.g. into the host's reverb) or to internal send effects.
- **How it works:**
  - `CREATE FX_SEND <chan> <cc 0..127> ['name']` returns `OK[id]` ([LSCP §6.4.28]).
  - By default the send uses the *last* audio channels of the channel's device, so you can add device channels first and the new send picks them up ([LSCP §6.4.28]).
  - A send has exactly as many audio channels as its sampler channel (stereo → stereo); routing both to one output makes it effectively mono. It can only route to the channel's own audio device ([LSCP §6.4.34]).
  - Fields: NAME, MIDI_CONTROLLER, LEVEL (linear factor), AUDIO_OUTPUT_ROUTING, EFFECT (`chain,pos` or NONE) ([LSCP §6.4.32]). Spec examples use CC 91 and CC 93.
  - Removing the destination effect sends the signal straight to the device outputs ([LSCP §6.4.36]).
  - Performance cost: sends need separate per-channel buffers, so only create them when needed ([LSCP §6.4.28]).
- **How the user uses it:** In VST mode, the user defines sends, MIDI-controls their level, and routes them to any of the plugin's VST outputs, then puts the sequencer's own reverb/chorus/delay on those outputs. Example from [WIN]: a large GM sample set playing GM files with real-time-controlled effects ([WIN §1]). In standalone mode with ReaRoute, the same idea works through Reaper's FX ([WIN §4.5]).
- **Source:** [LSCP §6.4.28–6.4.38, §8.12, §8.13], [WIN §1, §4.5]
- **LSCP:** `CREATE/DESTROY FX_SEND`, `GET/LIST FX_SENDS`, `GET FX_SEND INFO`, `SET FX_SEND NAME|AUDIO_OUTPUT_CHANNEL|EFFECT|MIDI_CONTROLLER|LEVEL`, `REMOVE FX_SEND EFFECT`; events `FX_SEND_COUNT`, `FX_SEND_INFO`
- **Priority:** Must (key feature named in [WIN])

### F-19 Internal send effects & effect chains

- **What it does:** Built-in audio effects (reverb, delay, compression…) that FX sends feed into.
- **How it works:**
  - Effects come from plugin systems on the host (example: LADSPA). Each effect has SYSTEM, MODULE (DLL path), NAME and DESCRIPTION. Numeric effect IDs can change after a rescan ([LSCP §6.11.1–6.11.3]).
  - `CREATE EFFECT_INSTANCE <system> <module> <name>` matches the module "softly" (exact, then case-insensitive, then without path/extension, then system+name only) so sessions move between machines and OSes. Use this form in saved sessions, not the numeric ID ([LSCP §6.11.4, §6.11.5]).
  - Instances have input controls (parameters) with DESCRIPTION, VALUE, optional RANGE_MIN/MAX, POSSIBILITIES, DEFAULT ([LSCP §6.11.9–6.11.11]).
  - **Send effect chains** belong to an audio device. Effects within a chain run in series; separate chains run in parallel. An FX send can enter a chain at its start or at any position ([LSCP §6.11 intro, §6.4.35]).
  - An instance can only be used in one place and can't be destroyed while in use ([LSCP §6.11.6, §6.11.17]).
  - Only *send* effects exist; insert and master effects are "planned" ([LSCP §6.11]).
- **How the user uses it:** Described only at protocol level: create an effect instance → add a send chain to the device → append/insert the instance → point a channel's FX send at the chain position → adjust the parameters. Not covered in [WIN]/[JS].
- **Source:** [LSCP §6.11.1–6.11.19, §6.4.35, §6.4.36, §8.26–8.29]
- **LSCP:** `GET/LIST AVAILABLE_EFFECTS`, `GET EFFECT INFO`, `CREATE/DESTROY EFFECT_INSTANCE`, `GET/LIST EFFECT_INSTANCES`, `GET EFFECT_INSTANCE INFO`, `GET EFFECT_INSTANCE_INPUT_CONTROL INFO`, `SET EFFECT_INSTANCE_INPUT_CONTROL VALUE`, `GET/LIST SEND_EFFECT_CHAINS`, `ADD/REMOVE SEND_EFFECT_CHAIN`, `GET SEND_EFFECT_CHAIN INFO`, `APPEND/INSERT/REMOVE SEND_EFFECT_CHAIN EFFECT`; events `EFFECT_INSTANCE_COUNT/INFO`, `SEND_EFFECT_CHAIN_COUNT/INFO`
- **Priority:** Should. The rebuild uses built-in JUCE DSP effects (reverb, delay, chorus, EQ/compressor) instead of hosting LADSPA.

---

## F. Instrument management

### F-20 MIDI instrument maps (bank/program → instrument)

- **What it does:** Lets bank select + program change messages switch the instrument on a channel ([JS ch.6], [LSCP §6.7]).
- **How it works:**
  - No maps exist at start-up, so program changes are ignored until a map exists and is assigned ([LSCP §6.7]).
  - A bank select is stored; the *next* program change does the switch ([LSCP §6.7]).
  - `ADD MIDI_INSTRUMENT_MAP ['name']` → `OK[id]`; map info has NAME and DEFAULT (true/false) ([LSCP §6.7.1, §6.7.5]).
  - `MAP MIDI_INSTRUMENT [NON_MODAL] <map> <bank 0..16383> <prog 0..127> <engine> '<file>' <index> <volume> [ON_DEMAND|ON_DEMAND_HOLD|PERSISTENT] ['name']` creates or replaces an entry ([LSCP §6.7.7]):
    - **ON_DEMAND:** loaded when a channel needs it, freed right away when no channel uses it.
    - **ON_DEMAND_HOLD:** loaded when needed, kept in memory afterwards.
    - **PERSISTENT:** loaded immediately when mapped and always kept.
    - No mode given: the instrument manager decides (usually ON_DEMAND, or keeps an existing entry's mode). Engines without instrument-manager support fall back to ON_DEMAND. Modes can affect other instruments in the same file, so frontends should read back the actual mode.
    - `<volume>` is a per-entry linear gain, so map levels can be balanced without editing files.
    - `NON_MODAL` returns at once (useful for PERSISTENT), but may hide errors.
  - Channel assignment: `SET CHANNEL MIDI_INSTRUMENT_MAP <chan> NONE|DEFAULT|<id>`. NONE (the default) ignores program changes; deleting an assigned map falls back to NONE ([LSCP §6.4.27]).
  - `UNMAP`, `CLEAR MIDI_INSTRUMENTS <map>|ALL` (clearing keeps the maps and their names), `REMOVE MIDI_INSTRUMENT_MAP <id>|ALL` ([LSCP §6.7.2, §6.7.10, §6.7.12]).
  - Entry info: NAME, ENGINE_NAME, INSTRUMENT_FILE, INSTRUMENT_NR, INSTRUMENT_NAME, LOAD_MODE, VOLUME ([LSCP §6.7.11]).
  - **Maps are lost when LinuxSampler stops.** Export them before quitting: *Actions → Export → MIDI Instrument Maps* ([JS ch.6]).
- **How the user uses it ([JS ch.6]):**
  1. Left-side pane → **MIDI Instruments** tab → **Add MIDI instrument map** → name → OK. (Edit = select + edit button or double-click; remove = remove button.)
  2. Pick the map in the combobox → **Add new MIDI instrument**, or easier, right-click an instrument in the Instruments Database → **Add To MIDI Map** → pick the map (several can be selected).
  3. On the channel, expand **Options** → choose the map in **MIDI Instrument Map**.
  4. Send bank/program changes from the keyboard to switch instruments.
- **Source:** [JS ch.6, ch.7 "Adding Instruments To MIDI Instrument Map"], [LSCP §6.4.27, §6.7.1–6.7.12, §8.16–8.19]
- **LSCP:** `ADD/REMOVE MIDI_INSTRUMENT_MAP`, `GET/LIST MIDI_INSTRUMENT_MAPS`, `GET MIDI_INSTRUMENT_MAP INFO`, `SET MIDI_INSTRUMENT_MAP NAME`, `MAP/UNMAP MIDI_INSTRUMENT`, `GET/LIST MIDI_INSTRUMENTS <map>|ALL`, `GET MIDI_INSTRUMENT INFO`, `CLEAR MIDI_INSTRUMENTS`, `SET CHANNEL MIDI_INSTRUMENT_MAP`; events `MIDI_INSTRUMENT_MAP_COUNT/INFO`, `MIDI_INSTRUMENT_COUNT/INFO`
- **Priority:** Should. Rebuild improvement: save maps with the plugin state so nothing is lost.

### F-21 Instruments database

- **What it does:** A backend-side catalogue that organises instruments into your own folder tree without moving files, lets a remote frontend browse instruments on the sampler machine, and searches by many criteria ([JS ch.7]).
- **How it works:**
  - Handled by the backend, not the frontend. Default file on Linux: `/var/lib/linuxsampler/instruments.db`. Several databases can exist: create one with `linuxsampler --create-instruments-db my_instruments.db`, select it with `--instruments-db-location`. Back it up by copying the file ([JS ch.7]).
  - `GET SERVER INFO` reports `INSTRUMENTS_DB_SUPPORT: yes|no` ([LSCP §6.6.5]). The first Windows release did not support it ([WIN §4.3]).
  - Directories: add, remove (`FORCE` for non-empty), count/list (`RECURSIVE`), info (DESCRIPTION, CREATED, MODIFIED as `YYYY-MM-DD HH:MM:SS`), rename, move, copy, set description ([LSCP §6.8.1–6.8.9]).
  - Adding instruments: `ADD DB_INSTRUMENTS [NON_MODAL] [RECURSIVE|NON_RECURSIVE|FLAT [FILE_AS_DIR]] '<db_dir>' '<file_or_dir>' [<index>]`. Only instruments not already in the DB are added. RECURSIVE rebuilds the subfolder tree; NON_RECURSIVE takes the top folder only; FLAT takes everything into one DB folder; FILE_AS_DIR puts each file's instruments in a folder named after the file. NON_MODAL returns a job ID ([LSCP §6.8.11]).
  - Job progress: FILES_TOTAL, FILES_SCANNED, SCANNING (current file), STATUS 0–100 ([LSCP §6.8.21]).
  - Instrument info: INSTRUMENT_FILE, INSTRUMENT_NR, FORMAT_FAMILY, FORMAT_VERSION, SIZE (bytes), CREATED, MODIFIED, DESCRIPTION, IS_DRUM, PRODUCT, ARTISTS, KEYWORDS (`; `-separated) ([LSCP §6.8.15]).
  - Search: `FIND DB_INSTRUMENTS [NON_RECURSIVE] <dir> NAME= SIZE=min..max CREATED= MODIFIED= DESCRIPTION= PRODUCT= ARTISTS= KEYWORDS= IS_DRUM= FORMAT_FAMILIES=`. Search strings are a regex, or words separated by spaces (OR) or `+` (AND) ([LSCP §6.8.20]). Directory search supports NAME/CREATED/MODIFIED/DESCRIPTION ([LSCP §6.8.10]).
  - Maintenance: `FIND LOST DB_INSTRUMENT_FILES` (files that no longer exist), `SET DB_INSTRUMENT FILE_PATH <old> <new>` (relink everywhere), `FORMAT INSTRUMENTS_DB` (wipe/recreate after corruption) ([LSCP §6.8.22–6.8.24]).
  - `/` inside names is escaped as `\x2f` ([LSCP §6.8]).
- **How the user uses it ([JS ch.7]):**
  1. **Window → Instruments Database** (or its toolbar button). It starts empty.
  2. Create folders: select the parent → **Actions → Create Directory** (or right-click a blank area).
  3. Add instruments: open the folder → **Actions → Add Instruments** → scan one file, or scan a file-system folder.
  4. Organise with Cut (Ctrl+X), Copy (Ctrl+C), Paste (Ctrl+V), Rename (F2), Delete (Del); these work on multiple selections.
  5. Load: right-click an instrument → **Load Instrument** → choose the channel (needs at least one channel).
  6. Right-click → **Add To MIDI Map** / **Add To Orchestra**.
  7. Search: **Edit → Find** (Ctrl+F).
- **Source:** [JS ch.7], [LSCP §6.6.5, §6.8.1–6.8.24, §8.21–8.25], [WIN §4.3]
- **LSCP:** all `… DB_INSTRUMENT…` commands above; events `DB_INSTRUMENT_DIRECTORY_COUNT/INFO`, `DB_INSTRUMENT_COUNT/INFO`, `DB_INSTRUMENTS_JOB_INFO`
- **Priority:** Should (SQLite-backed library browser with background scan + search)
- **Unclear:** the database engine/format is not stated in the sources.

### F-22 Orchestras (favourites)

- **What it does:** Bookmark lists of your most-used instruments; unlimited orchestras, each with unlimited instruments ([JS ch.5]).
- **How it works:** Stored by the *frontend*, not the backend, in `<jsampler-home>/orchestras.xml`; copy that file to move them. Independent of the instruments database ([JS ch.5]).
- **How the user uses it ([JS ch.5]):**
  - **Orchestras** tab → **Create new orchestra** → name + description → OK. Edit (button or double-click), remove.
  - Reorder: Alt+↑/↓ (one step), Alt+Shift+↑/↓ (top/bottom); works for both orchestras and instruments.
  - Add an instrument: pick the orchestra in the combobox → **Add new instrument**, or right-click in the Instruments Database → **Add To Orchestra** (multi-select).
  - Load: right-click → **Load Instrument** → channel, or the channel's instrument chooser → **Select instrument from orchestra** → pick orchestra + instrument → OK.
- **Source:** [JS ch.5, ch.7 "Adding Instruments To Orchestra…"]
- **LSCP:** none (frontend-only)
- **Priority:** Could (as "Favourites" lists in the browser)

---

## G. Sessions, routing & editing

### F-23 Session save/restore

- **What it does:** Saves and restores the full setup: devices, channels, loaded instruments, settings.
- **How it works:**
  - **VST mode:** happens automatically with the sequencer project. Saving the project saves LinuxSampler's settings and loaded samples; opening it reloads everything ([WIN §4.4]).
  - **Standalone:** sessions are `.lscp` files, i.e. scripts of LSCP commands. Blank lines and lines starting with `#` are ignored, so scripts can contain comments ([WIN §4.4], [LSCP §6.1]). Effects should be saved with the portable `CREATE EFFECT_INSTANCE <system> <module> <name>` form ([LSCP §6.11.5]).
- **How the user uses it ([WIN §4.4]):** In Fantasia, on the row with the round "S" logo icon: **3rd icon from the left** = save (type the `.lscp` extension yourself or the file won't show in the open dialog later); **2nd icon** = load (sets up MIDI/audio devices, creates channels and loads all instruments). JSampler also offers *Actions → Export → MIDI Instrument Maps* ([JS ch.6]).
- **Source:** [WIN §4.4], [LSCP §6.1, §6.11.5], [JS ch.6]
- **Priority:** Must (plugin state + standalone session files). LSCP-script import: Could.

### F-24 Routing standalone output into a sequencer

- **What it does:** Gets standalone audio into a DAW.
- **How it works:** Physical cables, or the card's internal ASIO routing. Reaper's ReaRoute is a virtual ASIO driver: pick ReaRoute as LinuxSampler's ASIO output and its channels appear as inputs in Reaper. Combined with MIDI-controlled FX sends, Reaper's effects become MIDI-controllable for LinuxSampler instruments ([WIN §4.5]).
- **How the user uses it:** Create the audio device with CARD = ReaRoute, then arm the matching inputs in Reaper ([WIN §4.5]).
- **Source:** [WIN §4.5]
- **Priority:** Won't-v1 as a feature; VST3 mode replaces it. Document in the user manual.

### F-25 Instrument editor integration (gigedit)

- **What it does:** Opens an instrument editor on the instrument loaded in a channel; edits can be heard immediately while playing.
- **How it works:** Editors install a plugin DLL into the sampler's plugins folder, loaded *only at start-up*. `EDIT CHANNEL INSTRUMENT <chan>` asks each editor plugin whether it can handle the instrument, uses the first that says yes, and spawns it *inside the sampler's process*, sharing the instrument data structures, so changes are heard straight away. Editors therefore always run on the sampler's machine ([LSCP §6.9]). gigedit handles almost all of the Gigasampler format: editing existing .gig files and creating new ones; the [SS] caption describes an early alpha and says to back up files ([SS]).
- **How the user uses it:** Not described step by step in the sources. A frontend action ("Edit instrument") triggers `EDIT CHANNEL INSTRUMENT`. Known issue: after saving in gigedit, the sampler could stop accepting GUI commands; restarting GUI and backend fixed it ([WIN §7]).
- **Source:** [LSCP §6.9], [SS], [WIN §7]
- **LSCP:** `EDIT CHANNEL INSTRUMENT <chan>`
- **Priority:** Won't-v1 (a full editor is a separate product). Could: a read-only instrument inspector (regions, key ranges).

### F-26 Virtual keyboard & MIDI activity monitoring

- **What it does:** The frontend can play notes and send controllers into a channel, and show MIDI activity.
- **How it works:** `SEND CHANNEL MIDI_DATA NOTE_ON|NOTE_OFF|CC <chan> <arg1> <arg2>`, meant for virtual keyboards, with **no real-time guarantee** ([LSCP §6.4.39]). Events `CHANNEL_MIDI` and `DEVICE_MIDI` report `NOTE_ON/NOTE_OFF <note> <velocity>` (0..127), but may drop events to keep the audio/MIDI threads real-time safe ([LSCP §8.6, §8.7]).
- **How the user uses it:** Clicks an on-screen keyboard; watches keys light up as MIDI arrives. (The sources only describe the protocol side.)
- **Source:** [LSCP §6.4.39, §8.6, §8.7]
- **Priority:** Should (JUCE `MidiKeyboardComponent` per channel, with incoming-note display)

---

## H. Control protocol (LSCP)

### F-27 LSCP request/response protocol

- **What it does:** A text protocol for configuring a running sampler and reading its state, locally or remotely ([LSCP abstract, §4]).
- **How it works:**
  - TCP, ASCII, CRLF-terminated lines; messages can arrive in fragments. Case-sensitive ([LSCP §1, §5.1]).
  - Results: `OK`, `OK[n]`, a single-line value, a multi-line block ending with `.`, `WRN[:n]:code:msg`, `ERR:code:msg` ([LSCP §5.1.1]).
  - Scope: configuration and status only. Notes and synthesis parameters go through MIDI ([LSCP §4]).
  - Versioning: compatible when the major versions are equal and the frontend's minor ≤ the sampler's minor. `GET SERVER INFO` returns DESCRIPTION, VERSION, PROTOCOL_VERSION, INSTRUMENTS_DB_SUPPORT ([LSCP §2, §6.6.5]).
  - Full grammar in BNF ([LSCP §7]). The grammar also lists `SET SHELL INTERACT|AUTO_CORRECT|DOC`, which section 6 doesn't describe (**Unclear**).
  - `SET ECHO 0|1` echoes commands back, per connection. `QUIT` closes the connection ([LSCP §6.5.3, §6.5.4]).
- **How the user uses it:** Indirectly through a frontend, or directly with telnet for scripting/debugging ([LSCP §6.5.4] mentions manual telnet use). JS Classic has an "LS console" panel ([SS], [JS ch.2]).
- **Source:** [LSCP §1–§7]
- **Priority:** Should: an internal command API modelled on LSCP. Could: an optional LSCP-compatible TCP server (off by default).
- **Unclear:** the TCP port number is not stated in the spec.

### F-28 Event subscription (subscribe/notify)

- **What it does:** Pushes state changes to frontends, so several clients stay in sync.
- **How it works:** `SUBSCRIBE <event>` → `NOTIFY:<event>:<data>` on the same connection only; never in the middle of another response; all subscriptions are dropped on disconnect, so clients must resubscribe ([LSCP §5.2]). Clients may use separate connections for commands and events. Many "info changed" events carry only an ID; the client then re-queries ([LSCP §8.2, §8.11]). Events: `AUDIO_OUTPUT_DEVICE_COUNT/INFO`, `MIDI_INPUT_DEVICE_COUNT/INFO`, `CHANNEL_COUNT`, `CHANNEL_INFO`, `CHANNEL_MIDI`, `DEVICE_MIDI`, `VOICE_COUNT`, `STREAM_COUNT`, `BUFFER_FILL`, `TOTAL_VOICE_COUNT`, `TOTAL_STREAM_COUNT`, `FX_SEND_COUNT/INFO`, `MIDI_INSTRUMENT_MAP_COUNT/INFO`, `MIDI_INSTRUMENT_COUNT/INFO`, `GLOBAL_INFO` (VOLUME/VOICES/STREAMS), `DB_INSTRUMENT_DIRECTORY_COUNT/INFO`, `DB_INSTRUMENT_COUNT/INFO`, `DB_INSTRUMENTS_JOB_INFO`, `EFFECT_INSTANCE_COUNT/INFO`, `SEND_EFFECT_CHAIN_COUNT/INFO`, `MISCELLANEOUS` (debug text) ([LSCP §7, §8]).
- **How the user uses it:** Indirectly: meters, lists and channel strips update live.
- **Source:** [LSCP §5.2, §8.1–8.30]
- **Priority:** Must (as an internal, lock-free engine→UI event/telemetry path)

### F-29 Character set, escape sequences & Windows paths

- **What it does:** Supports special characters in paths and names.
- **How it works:** Extended ASCII (0–255) since LSCP 1.2. Escapes: `\n \r \f \t \v \' \" \\ \OOO \xHH`. Backslashes in escaped fields must be doubled. `/` inside a name is `\x2f`/`\057`. Windows paths use forward slashes with a drive letter (`D:/Sounds/My.gig`) ([LSCP §7.1]).
- **Source:** [LSCP §7.1]
- **Priority:** Must (Unicode paths everywhere; the rebuild uses `juce::File`/UTF-8). LSCP escaping: only if the LSCP server is built.

### F-30 Connection commands

- **What it does:** Echo mode, quit, (un)subscribe, see F-27/F-28.
- **Source:** [LSCP §6.5]
- **Priority:** Could (only with the LSCP server)

### F-31 Security: no authentication

- **What it does / how:** LSCP has no authentication or authorisation, so running LinuxSampler may be a security risk for the host ([LSCP §9]).
- **Priority:** Must (as a requirement): any network control in the rebuild is off by default, binds to localhost, and is opt-in.

---

## I. Frontend UI

### F-32 JS Classic layout

- **What it does:** A standard desktop GUI with a left pane (Orchestras / MIDI Instruments tabs), an LS console, a status bar and toolbars. Each part can be hidden ([SS], [JS ch.2, ch.5, ch.6]).
- **How the user uses it:** Toggle panes for a compact view (the screenshots show "with" and "without" the left pane, console, status bar and toolbars).
- **Source:** [SS], [JS ch.1, ch.2]
- **Priority:** Should (collapsible browser panel + console/log panel)

### F-33 Fantasia skin-based view

- **What it does:** Modern skinned UI ([SS], [JS ch.1]) with tabs for MIDI Devices and Audio Devices, a master volume slider, and a channel strip pane. Each strip has a create button, **Load Instrument**, a load-progress readout, the instrument name, and an expandable **Options** panel (MIDI device/port/channel, audio output, MIDI instrument map). A session toolbar sits next to the "S" logo ([WIN §4.2–4.4], [JS ch.6]).
- **Source:** [SS], [WIN §4.2.1, §4.2.2, §4.3, §4.4], [JS ch.6]
- **Priority:** Must (the main layout of the rebuild's editor is modelled on this)

### F-34 Device management dialog (QSampler)

- **What it does:** Create/destroy MIDI and audio devices and edit device and port/channel parameters. The dialog is built at runtime from driver info ([SS]).
- **Source:** [SS], [LSCP §6.2, §6.3]
- **Priority:** Must for standalone (JUCE `AudioDeviceSelectorComponent` covers it)

### F-35 Mobile / remote frontend (JS Classic on Android)

- **What it does:** Android build of JS Classic; swipe between channel lanes and between sampler channels ([SS]).
- **Source:** [SS]
- **Priority:** Won't-v1

### F-36 Console-only operation

- **What it does:** The backend runs on a virtual console with no GUI ([SS]); in standalone Windows mode it's a black console window ([WIN §4.2]).
- **Source:** [SS], [WIN §4.2]
- **Priority:** Could (headless mode, only if the LSCP server is built)

---

## J. Known issues listed in the sources

From [WIN §7]. The rebuild must have tests that show these don't happen:

| # | Issue in LinuxSampler (Windows) | Requirement for the rebuild |
|---|---|---|
| KI-1 | Adding a channel could cause noise on other playing channels | Channel add/remove/load is glitch-free (no audio-thread allocation or locks) |
| KI-2 | CPU or disk overload produces noise | Graceful degradation: voice stealing, stream underrun → fade, not clicks; overload indicator |
| KI-3 | After saving in gigedit, the sampler stopped accepting GUI commands | Command processing never blocks on file I/O; editor/inspector actions are asynchronous |

---

## K. Feature matrix

Phases refer to `development-prompt.md`.

| ID | Feature | Priority | Phase |
|---|---|---|---|
| F-01 | Engine/UI separation (command API) | Must | 1 (API), 7 |
| F-02 | Standalone (ASIO/WASAPI + MIDI in) | Must | 0, 8 |
| F-03 | VST3 plugin, shared sample pool | Must / Should | 0, 4 |
| F-04 | Windows installer | Must | 9 |
| F-05 | Built-in GUI (+ optional remote) | Must / Could | 8 |
| F-06 | Format engines SFZ, SF2, GIG | Must | 2 |
| F-07 | Disk streaming | Must | 3 |
| F-08 | Voice limit & stealing | Must | 1 |
| F-09 | File/instrument inspection | Must | 2 |
| F-10 | Audio device setup (standalone) / output buses (VST3) | Must | 4, 8 |
| F-11 | MIDI inputs | Must | 4, 8 |
| F-12 | Sampler channels | Must | 4 |
| F-13 | Background instrument loading + progress | Must | 2 |
| F-14 | Channel MIDI routing | Must | 4 |
| F-15 | Channel audio routing | Must | 4 |
| F-16 | Volume / mute / solo | Must | 4 |
| F-17 | Global volume | Must | 4 |
| F-18 | FX sends (CC-controlled) | Must | 5 |
| F-19 | Internal send-effect chains | Should | 5 |
| F-20 | MIDI instrument maps | Should | 6 |
| F-21 | Instruments database | Should | 6 |
| F-22 | Favourites (orchestras) | Could | 6 |
| F-23 | Session save/restore | Must | 7 |
| F-24 | Standalone → DAW routing | Won't-v1 (doc only) | 9 |
| F-25 | Instrument editor | Won't-v1 (inspector: Could) | — |
| F-26 | Virtual keyboard + MIDI activity | Should | 8 |
| F-27 | LSCP-style command API / TCP server | Should / Could | 7 |
| F-28 | Event / telemetry system | Must | 1, 7 |
| F-29 | Unicode paths / escaping | Must | 2, 7 |
| F-30 | Connection commands | Could | 7 |
| F-31 | Network control off by default | Must | 7 |
| F-32 | Collapsible panels + console | Should | 8 |
| F-33 | Fantasia-style main layout | Must | 8 |
| F-34 | Device settings dialog | Must | 8 |
| F-35 | Mobile frontend | Won't-v1 | — |
| F-36 | Headless mode | Could | 7 |

---

## L. Open questions

1. **Licensing of LinuxSampler:** not stated in these four pages. Check the licence on linuxsampler.org before reusing *anything* (code, skins, icons, the name). The rebuild plan is clean-room either way.
2. **Format scope:** the sources name the engines (gig, sfz, sf2) but not the format details. Which GIG versions (2/3/4) and which SFZ opcodes are required for v1?
3. **Synthesis behaviour** (envelopes, filters, LFOs, release triggers, round-robin, keyswitches): not in the sources. Take it from the format specs; decide the v1 subset.
4. **Instrument scripting (e.g. NKSP):** not in the sources. In or out of scope?
5. **Disk-streaming parameters** (preload size, buffer size, refill thread count): not in the sources.
6. **Voice-stealing order** beyond "steal old voices": not specified.
7. **LSCP TCP port** and whether an LSCP-compatible server is wanted at all.
8. **SET SHELL commands** appear only in the LSCP grammar, without description.
9. **Instruments database engine/format:** not stated (SQLite assumed for the rebuild).
10. **Number of output buses** for VST3 (e.g. 1 main stereo + 7 aux stereo?) and the maximum number of sampler channels per instance.
11. **Effect set:** LADSPA hosting isn't applicable on Windows VST3; which built-in effects are needed?
