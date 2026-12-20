# Linus Sampler user manual

Linus Sampler is a 16-part streaming sampler for Windows. It runs as a VST3 plugin in your DAW or as a standalone
application (`Linus Sampler.exe`). It plays SFZ and SF2 instruments, streams long samples from disk, and has built-in send
effects, MIDI instrument maps and an instrument library.

## 1. First start

The first time you open Linus Sampler it installs a small demo set and loads **Linus Demo Keys** into channel 1. Play
the on-screen keyboard or any MIDI keyboard to hear it. The demo instruments are:

| Instrument | Format | What it shows |
| --- | --- | --- |
| Linus Demo Keys | SFZ | velocity layers and release |
| Linus Demo Pad | SFZ | slow attack, looped sustain |
| Linus Demo Drums | SFZ | one-shots and an exclusive hi-hat group (the closed hat cuts the open hat) |
| Linus Demo Strings (keyswitch) | SFZ | keyswitches: C1 selects sustain, C♯1 selects pizzicato |
| Demo Organ, Demo Bell, Demo Kit | SF2 | one SoundFont with three presets (the kit is in bank 128) |

To reinstall them, use **Settings > Reinstall demo instruments**. **Library > Open demo instruments folder** shows
where they are.

## 2. The window

| Area | What it does |
| --- | --- |
| Menu bar | File, Edit, Channels, Library, Effects, View, Help |
| Header | LCD readouts for voices (used / limit), disk streams (used / limit), CPU and stream buffer fill; master volume; Open session, Save, **+ Add channel** |
| Browser (left) | three tabs: **Library**, **Favourites**, **Maps** |
| Channel rack (centre) | one strip per sampler channel |
| Keyboard (bottom) | plays the selected channel; colours show sampled keys, keyswitches and playing notes |
| Status bar | last message, peak voices, stolen voices, disk underruns |
| Console (View > Show console) | the full log, including warnings from instrument files |

### Channel strip

From left to right: channel number and activity LED, instrument name (click it to load another instrument), MIDI
channel (Omni or 1–16), output (Main or one of seven aux stereo buses), volume, **M**ute, **S**olo, Reverb and Chorus
send knobs, a level meter and the **>** button. The **>** button opens the channel options: MIDI instrument map, FX
sends, effects, reset and remove.

- **Solo** mutes every channel that isn't soloed. A channel muted this way shows *muted by solo*.
- Select a channel by clicking its strip. The keyboard, the Load dialog and the Effects window follow the selection.

## 3. Loading instruments

There are several ways to load:

- Double-click an instrument in the **Library** or **Favourites** tab. It loads into the selected channel.
- Drag an instrument from the browser onto a channel strip, or onto the empty slot to create a new channel.
- Click the instrument name on a strip to open the **Load instrument** dialog. It has three tabs: *From file*, *From library* and *From favourites*.
- Use **Channels > Load instrument into selected channel…** (Ctrl+L).

Loading runs in the background, so other channels keep playing. The status bar reports when the load has finished, and the
console lists any warnings, such as unsupported SFZ opcodes.

## 4. Instrument library and favourites

**Library > Add instruments to library…** scans a folder or a single file. You choose how folders are created:

- **One folder per file**: each SF2 file becomes a folder of its presets.
- **Keep the folder structure (recursive)**: mirrors your disk layout.
- **Everything into one folder (flat)**.

Scans run in the background. The library is saved in your user data folder.

**Search** (Ctrl+F) matches names, descriptions, products and keywords:

- A space means OR: `piano rhodes`.
- `+` means AND: `piano+bright`.
- Regular expressions work: `^Demo`.

Right-click an item to rename it, edit its description, add it to favourites, add it to a MIDI instrument map, show it on
disk or remove it. Library actions include **Find lost files**, **Relink a moved file…** and **Reset library…**.

**Favourites** are named lists of instruments. Use **New list…** to create one. Rename, reorder (Alt+Up / Alt+Down) or
delete lists from the list menu.

## 5. MIDI instrument maps and program changes

A MIDI instrument map links bank and program numbers to instruments. When a channel uses a map, program changes switch
its instrument.

1. In the **Maps** tab, choose **New MIDI instrument map**.
2. Add entries: choose a bank (0–16383), a program (0–127), the instrument and a load mode:
   - **On demand**: load when it's used, free it when it's no longer used.
   - **Hold**: load the first time it's used, then keep it loaded.
   - **Persistent**: load now and keep it loaded. Switching to it is instant.
3. On a channel, open **>** and choose the map (or *Default map*, or *None* to ignore program changes).

When a program change needs to load something, the channel keeps playing the old instrument until the new one is
ready.

## 6. Effects and FX sends

Each channel can have up to 4 **FX sends**. A send taps the channel after its volume fader (post-fader). Its level is
also controlled by a MIDI CC: by default 91 for the first send and 93 for the second. A send can go to:

- an **effect chain**, or
- an output bus directly.

There are 4 **send-effect chains** with up to 4 effects each. The built-in effects are Reverb, Delay, Chorus,
Compressor and EQ. Open **Effects > Effects window…** to add chains, add or remove effects, bypass them and change
their controls.

The quickest start is **Effects > Add reverb chain with a send on the selected channel**. After that, the strip's
*Rev* knob controls the send level.

## 7. Outputs (plugin)

The plugin has a main stereo output and seven extra stereo outputs. The extra outputs are disabled until you enable
them in your DAW. Route a channel or a send to *Aux 1–7*. If an aux output is disabled in the host, its audio goes to
the main output, so nothing goes silent.

## 8. Sessions

The plugin saves its whole state with your DAW project. In the standalone application:

- **File > Save session** (Ctrl+S) writes an `.lsession` file. **Open session** (Ctrl+O) reads `.lsession` files and LSCP scripts.
- **File > Import LSCP script…** runs an LSCP script, such as an old LinuxSampler session. Commands that don't apply are
  reported in the console.
- **File > Export LSCP script…** writes the current session as LSCP 1.7 commands.
- **File > Export MIDI instrument maps…** writes only the maps.

## 9. Settings

**File > Settings…** (Ctrl+,) has these options:

- **Voice limit** (1–256, default 128) and **Disk stream limit** (default 200).
- **Pitch bend range** in semitones.
- **Interpolation**: cubic (Hermite) or linear.
- **LSCP network control**: off by default. When it's on, it listens on 127.0.0.1 only, on the port you set (default 8888).
  See [LSCP.md](LSCP.md).
- **Reinstall demo instruments** and **Open data folder**.

In the standalone application, **File > Audio and MIDI settings…** chooses the audio device (WASAPI or DirectSound),
the buffer size and the MIDI inputs.

## 10. Formats

### SFZ

Headers: `<control>`, `<global>`, `<master>`, `<group>`, `<region>`. Also `#define` and `#include`, and comments.

Supported opcodes:

- **Sample and mapping:** `sample`, `default_path`, `key`, `lokey`, `hikey`, `lovel`, `hivel`, `pitch_keycenter`,
  `note_offset`, `octave_offset`.
- **Pitch:** `pitch_keytrack`, `tune`, `transpose`.
- **Level:** `volume`, `pan`, `amp_veltrack`.
- **Envelope:** `ampeg_delay`, `ampeg_attack`, `ampeg_hold`, `ampeg_decay`, `ampeg_sustain`, `ampeg_release`.
- **Playback:** `loop_mode` (`no_loop`, `one_shot`, `loop_continuous`, `loop_sustain`), `loop_start`, `loop_end`,
  `offset`, `end`.
- **Triggers:** `trigger` (`attack`, `release`), `seq_length`, `seq_position`, `lorand`, `hirand`.
- **Keyswitches:** `sw_lokey`, `sw_hikey`, `sw_last`, `sw_default`.
- **Exclusive groups:** `group`, `off_by`, `polyphony_group`.
- **Filter:** `fil_type`, `cutoff`, `resonance`.
- **Labels:** `*_label`.

Other opcodes are skipped and listed as warnings in the console.

### SF2 (SoundFont 2.04)

All presets and banks, including the drum bank 128. Supported generators: key and velocity ranges, root key and tuning,
volume envelope, attenuation, pan, filter cut-off and Q, sample offsets, loop modes and exclusive class. Modulators are
not applied yet.

### GIG

`.gig` files are listed but can't be loaded yet (see DECISIONS D-011).

## 11. Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| Ctrl+O | Open session |
| Ctrl+S | Save session |
| Ctrl+L | Load instrument into the selected channel |
| Ctrl+F | Find instrument |
| Ctrl+, | Settings |
| F2 | Rename in the browser |
| Del | Remove from the library |
| Alt+Up / Alt+Down | Move favourites |
| Esc | Close a dialog |

## 12. Troubleshooting

| Problem | What to do |
| --- | --- |
| **"Disk underruns" goes up** | The disk can't keep up. Lower the disk stream limit, or move the samples to a faster drive. Affected notes fade out instead of clicking. |
| **"Stolen" goes up** | The voice limit was reached. Raise the voice limit in Settings. |
| **An instrument plays wrong notes or is missing layers** | Check the console for unsupported opcodes. |
| **Library items show as lost** | Use **Find lost files**, then **Relink a moved file…**. |
