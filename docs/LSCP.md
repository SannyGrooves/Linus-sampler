# LSCP support

Linus Sampler understands a subset of LSCP 1.7, the text protocol LinuxSampler front-ends use. LSCP is used in three
places:

- **Import LSCP script** (File menu): run a script, for example a session saved by another LSCP front-end.
- **Export LSCP script / Export MIDI instrument maps**: write the current state as LSCP commands.
- **Network control** (Settings, off by default): a TCP server on `127.0.0.1`, default port 8888, for local LSCP
  clients. It never listens on other network interfaces.

The implementation follows the published protocol text only (see `development-prompt.md`, clean-room rule).

## Replies

| Reply | Meaning |
| --- | --- |
| `OK` / `OK[<id>]` | Success; `<id>` is the new object's id. |
| `WRN:<code>:<text>` | Accepted, with a warning (for example device commands, which are handled by the host). |
| `ERR:<code>:<text>` | Rejected. |
| Multi-line results | `KEY: value` lines ending with a line containing only `.`. |

## Supported commands

### Server and connection

`GET SERVER INFO`, `SET ECHO <0|1>`, `QUIT`, `GET AVAILABLE_ENGINES`, `LIST AVAILABLE_ENGINES`, `GET ENGINE INFO <engine>`.

Engines are `SFZ`, `SF2` and `GIG`; the GIG engine loads nothing yet.

### Instrument files

`GET FILE INSTRUMENTS <file>`, `LIST FILE INSTRUMENTS <file>`, `GET FILE INSTRUMENT INFO <file> <index>`.

### Sampler channels

- **Create, remove and list:** `ADD CHANNEL`, `REMOVE CHANNEL <ch>`, `GET CHANNELS`, `LIST CHANNELS`.
- **Load:** `LOAD ENGINE <engine> <ch>`, `LOAD INSTRUMENT [NON_MODAL] <file> <index> <ch>`.
- **Query:** `GET CHANNEL INFO <ch>`, `GET CHANNEL VOICE_COUNT <ch>`, `GET CHANNEL STREAM_COUNT <ch>`.
  `GET CHANNEL BUFFER_FILL … <ch>` answers `NA`.
- **Settings:** `SET CHANNEL VOLUME <ch> <volume>`, `SET CHANNEL MUTE <ch> <0|1>`, `SET CHANNEL SOLO <ch> <0|1>`,
  `SET CHANNEL MIDI_INPUT_CHANNEL <ch> <0-15|ALL>`, `SET CHANNEL AUDIO_OUTPUT_CHANNEL <ch> <audio-ch> <out-ch>`,
  `SET CHANNEL MIDI_INSTRUMENT_MAP <ch> <map|NONE|DEFAULT>`.
- **Reset:** `RESET CHANNEL <ch>`, `RESET`.

`AUDIO_OUTPUT_CHANNEL` picks the output bus: output channels 0/1 are the main bus, 2/3 are aux 1, and so on.
`GET CHANNEL INFO` reports `MUTE: MUTED_BY_SOLO` when another channel's solo silences this one.

### Global settings

`GET|SET VOLUME`, `GET|SET VOICES`, `GET|SET STREAMS`, `GET TOTAL_VOICE_COUNT`, `GET TOTAL_VOICE_COUNT_MAX`,
`GET TOTAL_STREAM_COUNT`.

### FX sends

- **Create, remove and list:** `CREATE FX_SEND <ch> <cc> [<name>]`, `DESTROY FX_SEND <ch> <send>`, `GET FX_SENDS <ch>`,
  `LIST FX_SENDS <ch>`, `GET FX_SEND INFO <ch> <send>`.
- **Settings:** `SET FX_SEND NAME|LEVEL|MIDI_CONTROLLER <ch> <send> <value>`,
  `SET FX_SEND AUDIO_OUTPUT_CHANNEL <ch> <send> <audio-ch> <out-ch>`.
- **Effects:** `SET FX_SEND EFFECT <ch> <send> <chain> <position>`, `REMOVE FX_SEND EFFECT <ch> <send>`.

### Effects and send-effect chains

- **Available effects:** `GET AVAILABLE_EFFECTS`, `LIST AVAILABLE_EFFECTS`, `GET EFFECT INFO <n>`. The effects are
  Reverb, Delay, Chorus, Compressor and EQ, with `SYSTEM: LINUS` and `MODULE: builtin`.
- **Effect instances:** `CREATE EFFECT_INSTANCE <n>` (or `<system> <module> <name>`), `DESTROY EFFECT_INSTANCE <id>`,
  `GET EFFECT_INSTANCES`, `LIST EFFECT_INSTANCES`, `GET EFFECT_INSTANCE INFO <id>`.
- **Effect controls:** `GET EFFECT_INSTANCE_INPUT_CONTROL INFO <id> <param>`,
  `SET EFFECT_INSTANCE_INPUT_CONTROL VALUE <id> <param> <value>`.
- **Chains:** `ADD SEND_EFFECT_CHAIN <device>`, `REMOVE SEND_EFFECT_CHAIN <device> <chain>`,
  `GET|LIST SEND_EFFECT_CHAINS <device>`, `GET SEND_EFFECT_CHAIN INFO <device> <chain>`,
  `APPEND SEND_EFFECT_CHAIN EFFECT <device> <chain> <id>`,
  `INSERT SEND_EFFECT_CHAIN EFFECT <device> <chain> <position> <id>`,
  `REMOVE SEND_EFFECT_CHAIN EFFECT <device> <chain> <position>`.

The `<device>` argument is accepted but ignored, because chains belong to the plugin instance.

### MIDI instrument maps

- **Maps:** `ADD MIDI_INSTRUMENT_MAP [<name>]`, `REMOVE MIDI_INSTRUMENT_MAP <map|ALL>`, `GET|LIST MIDI_INSTRUMENT_MAPS`,
  `GET MIDI_INSTRUMENT_MAP INFO <map>`, `SET MIDI_INSTRUMENT_MAP NAME <map> <name>`.
- **Entries:** `MAP MIDI_INSTRUMENT [NON_MODAL] <map> <bank> <prog> <engine> <file> <index> <volume> [ON_DEMAND|ON_DEMAND_HOLD|PERSISTENT] [<name>]`,
  `UNMAP MIDI_INSTRUMENT <map> <bank> <prog>`, `CLEAR MIDI_INSTRUMENTS <map|ALL>`,
  `GET|LIST MIDI_INSTRUMENTS <map|ALL>`, `GET MIDI_INSTRUMENT INFO <map> <bank> <prog>`.

### Events (network server only)

`SUBSCRIBE <event>` / `UNSUBSCRIBE <event>`. The server then sends `NOTIFY:<event>:<payload>` lines for:

- `CHANNEL_COUNT`, `CHANNEL_INFO`, `VOICE_COUNT`, `TOTAL_VOICE_COUNT`
- `FX_SEND_COUNT`, `FX_SEND_INFO`
- `EFFECT_INSTANCE_COUNT`, `EFFECT_INSTANCE_INFO`
- `SEND_EFFECT_CHAIN_COUNT`, `SEND_EFFECT_CHAIN_INFO`
- `MIDI_INSTRUMENT_MAP_COUNT`, `MIDI_INSTRUMENT_MAP_INFO`, `MIDI_INSTRUMENT_INFO`
- `GLOBAL_INFO`

## Accepted with a warning

Audio and MIDI device commands, such as `CREATE AUDIO_OUTPUT_DEVICE`, `SET CHANNEL AUDIO_OUTPUT_DEVICE` and `ADD CHANNEL MIDI_INPUT`, reply
`WRN:200`. In a plugin the host owns the devices; in the standalone they're set in **Audio and MIDI settings**.
Because of this, old session scripts still import without errors. `SEND CHANNEL MIDI_DATA` replies `WRN:201`.

## Not supported

These commands reply `ERR`:

- **Instruments database** (`*_DB_INSTRUMENT*`): the library lives in the UI and is managed there.
- **Instrument editor** commands.
- **Format-specific parameters** that the built-in engine doesn't have.

## Example

```
ADD CHANNEL
LOAD INSTRUMENT 'C:/Samples/Piano.sfz' 0 0
SET CHANNEL VOLUME 0 0.8
ADD SEND_EFFECT_CHAIN 0
CREATE EFFECT_INSTANCE 0
APPEND SEND_EFFECT_CHAIN EFFECT 0 0 0
CREATE FX_SEND 0 91 'Reverb'
SET FX_SEND EFFECT 0 0 0 0
ADD MIDI_INSTRUMENT_MAP 'Live set'
MAP MIDI_INSTRUMENT 0 0 0 SFZ 'C:/Samples/Piano.sfz' 0 1.0 PERSISTENT 'Piano'
SET CHANNEL MIDI_INSTRUMENT_MAP 0 0
```

To try the server, enable network control in Settings, then connect with any line-based client, for example
`ncat 127.0.0.1 8888`. Each command ends with a newline.
