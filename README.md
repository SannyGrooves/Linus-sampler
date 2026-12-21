<p align="center">
  <img src="docs/images/banner.png" alt="Linus Sampler" width="100%">
</p>

<p align="center">
  <a href="https://github.com/SannyGrooves/Linus-sampler/actions/workflows/build.yml"><img alt="Build" src="https://github.com/SannyGrooves/Linus-sampler/actions/workflows/build.yml/badge.svg"></a>
  <img alt="Platform" src="https://img.shields.io/badge/platform-Windows%2010%2F11%20x64-0b74c4">
  <img alt="Formats" src="https://img.shields.io/badge/plugin-VST3%20%2B%20standalone-ffb347">
  <img alt="JUCE" src="https://img.shields.io/badge/JUCE-8.0.15-8ea4b8">
  <img alt="C++" src="https://img.shields.io/badge/C%2B%2B-20-4ecdc4">
  <img alt="pluginval" src="https://img.shields.io/badge/pluginval-strictness%2010%20passing-2ea44f">
  <img alt="Version" src="https://img.shields.io/badge/version-0.9.0-lightgrey">
</p>

<p align="center">
  <b>A 16-part streaming sampler for Windows.</b><br>
  Load SFZ and SoundFont 2 instruments, stream large libraries from disk, route channels to 8 stereo outputs,<br>
  add send effects, switch sounds with MIDI program changes, and script it all with LSCP.
</p>

<p align="center">
  <a href="#features">Features</a> ·
  <a href="#screenshots">Screenshots</a> ·
  <a href="#install">Install</a> ·
  <a href="#build-from-source">Build</a> ·
  <a href="#architecture">Architecture</a> ·
  <a href="#project-status">Status</a> ·
  <a href="docs/USER_MANUAL.md">User manual</a>
</p>

---

<p align="center">
  <img src="docs/screenshots/main-window.png" alt="Linus Sampler main window with five channels playing" width="92%">
  <br><sub>The standalone app with five channels loaded and notes playing: voice and stream counters at the top, the channel rack, and the keyboard showing sampled keys.</sub>
</p>

## Features

| | |
| --- | --- |
| 🎹 **16 channels per instance** | Each channel has its own instrument, MIDI channel (Omni or 1–16), volume, mute and solo, and output bus. |
| 💾 **Disk streaming** | Short samples load into RAM. Long samples play from a 32k-frame RAM head while a streaming thread reads the rest from disk. If the disk can't keep up, the note fades out instead of clicking, and the underrun is counted. |
| 📂 **SFZ and SF2** | SFZ with `#define` and `#include`, velocity layers, round robin, keyswitches, release triggers, exclusive groups, loops and filters. SoundFont 2.04 with all presets and the drum bank. |
| 🔊 **Up to 256 voices** | Cubic (Hermite) or linear interpolation, an AHDSR envelope and a state-variable filter. When the limit is reached, voices are stolen in a fixed order with a 5 ms fade. |
| 🎛️ **Send effects** | **R3 Verb** (hardware-style hall/room/plate/spring reverb, 9 voicings, from the R3Verb core), **Groove Delay** (tempo sync, ducking/swell, pan and time modulation, from the Dynamic Groove Delay core), plus the simple Reverb, Delay, Chorus, Compressor and EQ, in 4 chains of up to 4 effects each. FX sends are post-fader and follow a MIDI CC (91 and 93 by default). |
| 🎚️ **Master EQ** | 6-band General EQ on the main output (GeneralEQ-24B analog-matched filter design): bell, shelves, cuts up to 96 dB/oct, notch, band pass, tilt. Response curve with draggable bands; opens from the **EQ** button next to the master volume. Bell, shelf and Flat Tilt bands can be made **dynamic** (GeneralEQ-24B dynamic EQ): they pull their frequency range down when it goes over a threshold, by up to 30 dB, at up to 20:1, so a band works as a frequency-selective limiter. Gain reduction shows on the curve and in meters. Saved with the session. |
| 🔀 **8 stereo outputs** | The main bus plus 7 aux buses for mixing in your DAW. If an aux bus is disabled in the host, its audio goes to the main output, so nothing goes silent. |
| 🗂️ **MIDI instrument maps** | Bank and program to instrument, with three load modes: *On demand*, *Hold* and *Persistent*. During a program change the old sound keeps playing until the new one has loaded. |
| 📚 **Instrument library** | Scans folders in the background. Search with regular expressions (a space means OR, `+` means AND). Includes favourite lists, finding lost files and relinking moved ones. |
| 🏷️ **Library browser and bulk import** | **Library > Library browser** (Ctrl+B) lists all 17 categories with counts beside a sortable table of every instrument and a details pane. **Bulk import** takes many folders and .sfz / .sf2 files at once (or drop them on the window) and sorts each instrument into a category by its name, its General MIDI program (SoundFont presets, bank 128 is drums) or its folder names, into a library folder per category. Change a category with a right-click; categories set by hand stay when you categorise again. |
| 📜 **LSCP 1.7 subset** | Import and export LSCP scripts, run commands in the built-in console, or turn on an optional server for local LSCP clients (localhost only, off by default). |
| 🖱️ **Drag and drop** | Drop instruments from the browser or Windows Explorer onto a channel, or onto the empty slot to create a new channel. |
| 🧪 **Tested** | 47 automated test cases (788 assertions), including a golden audio render and editor smoke tests. pluginval passes at strictness 10, and so does Steinberg's VST3 validator. |

The full feature analysis, with how each feature works and how you use it, is in [features.md](features.md).

## Screenshots

All of these screenshots come from the real application, captured on a Linux build running under Xvfb with live audio
from a JACK dummy driver. The Windows build looks the same.

<table>
  <tr>
    <td width="50%"><img src="docs/screenshots/menu-file.png" alt="File menu"><br><sub><b>File menu</b>: sessions, LSCP import and export, settings.</sub></td>
    <td width="50%"><img src="docs/screenshots/menu-library-context.png" alt="Library context menu"><br><sub><b>Library context menu</b>: load into any channel, map, favourite, rename.</sub></td>
  </tr>
  <tr>
    <td><img src="docs/screenshots/load-dialog.png" alt="Load instrument dialog"><br><sub><b>Load instrument</b>: from a file, the library or favourites, with instrument details.</sub></td>
    <td><img src="docs/screenshots/effects-dialog.png" alt="Effects window"><br><sub><b>Effects</b>: a reverb send on CC 91 feeding a Reverb → Delay chain.</sub></td>
  </tr>
  <tr>
    <td><img src="docs/screenshots/maps-and-console.png" alt="MIDI instrument map and LSCP console"><br><sub><b>MIDI instrument map and LSCP console</b>: the map was created by typing LSCP commands.</sub></td>
    <td><img src="docs/screenshots/settings-dialog.png" alt="Settings"><br><sub><b>Settings</b>: voice and stream limits, interpolation, optional local LSCP server.</sub></td>
  </tr>
  <tr>
    <td><img src="docs/screenshots/menu-channels.png" alt="Channels menu"><br><sub><b>Channels menu</b></sub></td>
    <td><img src="docs/screenshots/menu-effects.png" alt="Effects menu"><br><sub><b>Effects menu</b>: one click adds a reverb chain and a send.</sub></td>
  </tr>
</table>

<p align="center">
  <img src="docs/screenshots/keyboard-keyswitch.png" alt="Keyboard with keyswitches" width="92%">
  <br><sub>The keyboard for the keyswitch demo: teal keys switch articulation, cream keys have samples, and amber keys are playing.</sub>
</p>

<details>
<summary><b>Design concepts and the marketing page</b></summary>
<br>

These concept images came before the build and are used on the marketing page, [`website/index.html`](website/index.html).

<table>
  <tr>
    <td width="50%"><img src="website/images/gui-main-window.png" alt="Concept: main window"></td>
    <td width="50%"><img src="website/images/gui-effects.png" alt="Concept: effects"></td>
  </tr>
  <tr>
    <td><img src="website/images/gui-load-instrument.png" alt="Concept: load instrument"></td>
    <td><img src="website/images/gui-midi-maps.png" alt="Concept: MIDI maps"></td>
  </tr>
  <tr>
    <td><img src="website/images/menu-file.png" alt="Concept: File menu"></td>
    <td><img src="website/images/menu-library-context.png" alt="Concept: library context menu"></td>
  </tr>
</table>
</details>

## Install

Every push to `main` is built on GitHub Actions. To get a build:

1. Open the latest green run under [**Actions → build**](https://github.com/SannyGrooves/Linus-sampler/actions/workflows/build.yml).
2. Download the **LinusSampler-windows-x64-Release** artifact.
3. Install it:
   - **VST3:** copy `Linus Sampler.vst3` to `C:\Program Files\Common Files\VST3\`, then rescan plugins in your DAW.
   - **Standalone:** run `Linus Sampler.exe`. In **File → Audio and MIDI settings…**, pick your audio device (WASAPI or DirectSound) and MIDI inputs.

On first start, a demo set (Keys, Pad, Drums, keyswitched Strings and a three-preset SoundFont) is installed and
loaded. From there, open the [user manual](docs/USER_MANUAL.md).

> **Installer:** an Inno Setup script is planned for Phase 9. Until then, use the artifacts above.

## Build from source

You need Git, CMake 3.25 or newer, and Visual Studio 2022 (with the *Desktop development with C++* workload). JUCE and
Catch2 are downloaded automatically.

```powershell
git clone https://github.com/SannyGrooves/Linus-sampler.git
cd Linus-sampler
cmake -S . -B build -A x64 -DENABLE_LSCP_SERVER=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

The outputs end up in `build/LinusSampler_artefacts/Release/`, in the `VST3/` and `Standalone/` folders.

| CMake option | Default | What it does |
| --- | --- | --- |
| `ENABLE_LSCP_SERVER` | `OFF` | Builds in the local LSCP server. It stays off until the user turns it on in Settings. |
| `BUILD_TESTS` | `ON` | Builds the Catch2 test suite (`LinusTests`). |
| `LINUS_LTO` | `OFF` | Link-time optimisation. Gives smaller, faster binaries, but linking is much slower. |
| `ASIO_SDK_DIR` | *(empty)* | Path to the Steinberg ASIO SDK. Setting it enables ASIO; see [licensing](docs/LICENSING.md) first. |

Linux builds work too (`-G Ninja`). They're used for development and CI, and also support JACK.

### Command-line renderer

`linus-render` plays a MIDI file through an instrument offline. It's handy for regression tests and for checking libraries:

```bash
linus-render "Piano.sfz" song.mid out.wav --rate 48000 --voices 128
linus-render --demo ./demo-instruments     # writes the demo set
```

## Architecture

```mermaid
flowchart LR
    subgraph UI["Message thread"]
        Editor["Editor<br/>rack · browser · dialogs"] --> Sampler["Sampler<br/>command API"]
        Lscp["LSCP interpreter<br/>console · scripts · server"] --> Sampler
        Library["Instrument library<br/>favourites · maps"] --> Sampler
    end
    subgraph BG["Background threads"]
        Loader["Loader pool<br/>SFZ · SF2"]
        Streamer["Disk streamer"]
    end
    subgraph RT["Audio thread · no locks, no allocation"]
        Engine["Engine<br/>16 channels · 320-voice pool"] --> Mixer["Mixer<br/>sends · 4 FX chains"] --> Buses["8 stereo buses"]
    end
    Sampler -- "atomics & FIFOs" --> Engine
    Sampler --> Loader -- "ready instruments" --> Sampler
    Streamer -- "ring buffers" --> Engine
    Pool[("Sample pool<br/>shared between instances")] --- Loader
    Pool --- Engine
```

- **Real-time safe:** the audio thread never allocates, locks or does I/O. Settings are atomics; program changes and
  finished loads go through FIFOs. Old instruments and effects are deleted on the message thread after a 2-second delay.
- **Shared sample pool:** several plugin instances that load the same library share its RAM.
- **Sessions:** the plugin's state is a versioned `ValueTree` stored with your DAW project. The standalone app saves `.lsession` files
  and can also export LSCP.

More detail is in [ARCHITECTURE.md](docs/ARCHITECTURE.md) and the design decisions (D-001 to D-018) in
[DECISIONS.md](docs/DECISIONS.md).

## Project status

The project was built in phases from [development-prompt.md](development-prompt.md). Each phase has a report in
[`phase-reports/`](phase-reports).

| Phase | Scope | Status |
| --- | --- | --- |
| 0 | Project skeleton, CI, pluginval | ✅ Done (Windows CI green) |
| 1 | Engine core: voices, RAM playback, voice limit | ✅ Done |
| 2 | SFZ and SF2 loaders, background loading | ✅ Done · GIG deferred (D-011) |
| 3 | Disk streaming | ✅ Done · 4 GB library test pending on Windows |
| 4 | Channels, routing and mixer | ✅ Done |
| 5 | FX sends and send-effect chains | ✅ Done |
| 6 | MIDI instrument maps, library and favourites | ✅ Done |
| 7 | Sessions, LSCP and the optional server | ✅ Done |
| 8 | User interface | ✅ Done |
| 9 | Installer, release and DAW sign-off | 🟡 Waiting for the owner: licence choice, DAW tests on Windows, installer |

The phase reports give the open items for each phase. They include the checks that can only be done in a Windows DAW.

### Performance

Measured on a 2-core Intel Xeon at 2.10 GHz (Linux build), at 48 kHz with 128-sample buffers. Run `LinusTests "[.bench]"` to measure your own machine.

| Load | CPU (one core) |
| --- | --- |
| 128 voices, cubic interpolation | 9.8 % |
| 256 voices, cubic interpolation | 19.6 % |
| 256 voices, linear interpolation | 10.6 % |
| 128 voices streamed from disk, in real time | 11.6 % (0 underruns) |
| 128 voices with sends into a Reverb → Delay → Chorus chain | under 1 point more than without sends |

The library scans 1 000 SFZ files in about 50 ms, and a regex search over them takes about 2 ms.

## Testing

```bash
ctest --test-dir build --output-on-failure            # all tests
./build/tests/LinusTests "[golden]"                    # golden render only
LINUS_UPDATE_GOLDEN=1 ./build/tests/LinusTests "[golden]"   # re-record the reference
```

The test suite covers:

- **Engine:** voice stealing, keyswitches, round robin, exclusive groups and release triggers.
- **Formats:** SFZ parsing and SF2 parsing.
- **Disk streaming:** slow-disk underrun fades.
- **Mixing:** sends and routing.
- **Control:** LSCP commands and the server, instrument maps, the library and sessions.
- **Plugin and editor:** processor state and editor smoke tests.
- **Golden render:** a demo phrase rendered and compared with a recorded reference.

CI also runs pluginval at strictness 10 and Steinberg's VST3 validator on every push. See [TESTING.md](docs/TESTING.md).

## Clean-room notice

Linus Sampler is an independent implementation. Its feature set was studied from LinuxSampler's public documentation and
the LSCP 1.7 specification. No source code, artwork or assets from LinuxSampler, libgig, gigedit, QSampler or JSampler were
read, copied or used. Linus Sampler is not affiliated with the LinuxSampler project.

## Licence

The licence still has to be chosen by the owner. JUCE 8 is available under AGPLv3 or a commercial licence, and that
choice decides the licence of Linus Sampler (see [LICENSING.md](docs/LICENSING.md)). The fonts Archivo and DSEG14 are under the SIL
Open Font Licence.

<sub>VST is a trademark of Steinberg Media Technologies GmbH, registered in Europe and other countries. Windows is a trademark of the Microsoft group of companies.</sub>
