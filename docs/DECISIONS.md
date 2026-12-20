# Design decisions

One entry per decision the sources leave open or the plan leaves to the implementer.
Format: context → decision → consequences. Phase reports link to these entries.

## D-001 Product name: "Linus Sampler" (Phase 0)

- **Context:** `development-prompt.md` uses the working title "OpenStream Sampler"; the owner calls the project
  "the Linus sampler" and named the repository `linus-sampler`.
- **Decision:** `PRODUCT_NAME` = "Linus Sampler", CMake target `LinusSampler`, plugin code `Lnsm`,
  manufacturer code `Sgrv`, bundle ID `com.sannygrooves.linussampler`.
- **Consequences:** binaries are `Linus Sampler.vst3` / `Linus Sampler.exe`. The name is one CMake cache variable,
  but the plugin/manufacturer codes must **not** change after release, or hosts will treat it as a new plugin.
  Note: the name is close to "LinuxSampler"; review for trademark/confusion before public release.

## D-002 JUCE pinned via FetchContent (Phase 0)

- **Decision:** JUCE `8.0.15`, Catch2 `v3.16.1`, fetched shallowly at configure time. CI caches the sources.
- **Consequences:** reproducible builds; upgrading is a one-line change, recorded in the phase report.

## D-003 Static MSVC runtime (Phase 0)

- **Decision:** `CMAKE_MSVC_RUNTIME_LIBRARY = MultiThreaded[Debug]`.
- **Consequences:** the plugin and exe don't need the VC++ redistributable; the installer stays simple.

## D-004 Output buses: main stereo + 7 aux stereo, aux disabled by default (Phase 0)

- **Context:** F-15 / F-18 need per-channel and FX-send routing to separate host outputs; `features.md` §L.10 is open.
- **Decision:** `LINUS_NUM_AUX_STEREO = 7` (CMake cache variable). Main bus must be stereo; each aux is stereo or disabled;
  no audio inputs.
- **Consequences:** hosts show one stereo output by default; users enable more in the host. Changing the bus count
  after release changes the plugin's I/O signature, so it's fixed from now on.

## D-005 Linux development build alongside Windows (Phase 0)

- **Context:** the development machine for this phase runs Linux; the product targets Windows.
- **Decision:** the same CMake project builds on Linux (VST3 + standalone) for fast local tests and pluginval;
  GitHub Actions `windows-latest` builds and validates the Windows binaries, which are the release artefacts.
- **Consequences:** platform-specific code must stay behind JUCE abstractions. Windows-only items
  (ASIO, installer, DAW smoke tests) are verified in CI or manually on Windows.

## D-006 Allocation guard via global operator new/delete replacement (Phase 0)

- **Decision:** the test executable replaces all global `operator new/delete` variants and counts calls made while
  a thread is marked as the audio thread (`ScopedAudioThread`). Guard tests use explicit `::operator new` calls,
  because optimisers may elide new/delete expression pairs.
- **Consequences:** only catches C++ heap use (not `malloc` from C libraries or OS calls); good enough as a gate,
  complemented by code review of the audio path.

## D-007 Product name "Linus Sampler" and original artwork (Phases 0–8)

- **Context:** the clean-room rule forbids reusing LinuxSampler, QSampler, JSampler or gigedit names and artwork.
- **Decision:** the product is called Linus Sampler (plugin code `Lnsm`, manufacturer `Sgrv`). The UI uses an original
  "rack" design with Archivo (UI text) and DSEG14 (LCD readouts), both under the SIL Open Font Licence and embedded
  in the binary.
- **Consequences:** no third-party artwork ships with the product; the fonts' licence texts ship in `assets/fonts/`.

## D-008 Voice stealing order (Phase 1)

- **Decision:** when the voice limit is reached, steal (1) the oldest voice already in release, then (2) the oldest
  voice on the same channel, then (3) the oldest voice overall. A stolen voice fades out over 5 ms.
- **Consequences:** the newest notes always sound; there are no clicks. The 320-slot pool is larger than the maximum limit
  of 256, so fading voices never block new ones.

## D-009 Opcode and generator subsets (Phase 2)

- **Decision:** SFZ supports the opcodes listed in `docs/USER_MANUAL.md` (§ Formats). Unknown opcodes are skipped and reported
  once per file as warnings. SF2 supports the 2.04 generators for ranges, tuning, volume envelope, attenuation, pan,
  filter cut-off/Q, sample offsets, loop modes, exclusive class and root key; modulators are ignored.
- **Consequences:** most SFZ and SF2 libraries load and play; advanced modulation (LFOs, mod envelopes, CC curves) is
  future work, tracked in the Phase 2 report.

## D-010 Preload size and streaming threshold (Phase 3)

- **Decision:** samples up to 262 144 frames load fully into RAM. Longer samples keep a 32 768-frame RAM head and stream
  the rest from disk through a dedicated thread, using a 16 384-frame ring buffer per voice. Looped samples and all SF2
  samples stay in RAM.
- **Consequences:** fast note-on with a bounded memory footprint for large libraries. Underruns are detected ahead of time
  and the voice fades out (no click); every underrun is counted and shown in the status bar.

## D-011 GIG support deferred (Phase 2)

- **Context:** the clean-room rule allows GIG support only from documentation the owner has approved.
- **Decision:** a GIG loader is registered but returns "GIG support is not available yet". No GIG code is written until the
  owner approves the documentation sources.
- **Consequences:** `.gig` files show up in the browser and produce a clear error when loaded.

## D-012 FX sends are post-fader (Phase 4)

- **Decision:** send levels apply after the channel volume and mute/solo. A send is controlled by a MIDI CC (default 91 for
  reverb, 93 for chorus) and ramps smoothly over each block.
- **Consequences:** muting a channel also mutes its sends, as on a hardware desk.

## D-013 Built-in effects instead of LADSPA (Phase 4)

- **Context:** LADSPA is not available on Windows, and hosting VST plugins inside a plugin adds risk.
- **Decision:** five built-in effects: Reverb, Delay, Chorus, Compressor and EQ. They run in 4 send-effect chains of up to
  4 slots each.
- **Consequences:** sessions are portable and the audio path is fully under our control. Hosting third-party effects can
  come later.

## D-014 JSON instrument library instead of SQLite (Phase 6)

- **Decision:** the instrument library is stored as JSON in the user data folder; favourites are stored as XML. Search
  supports regular expressions; a space means OR and `+` means AND.
- **Consequences:** no extra native dependency. Search runs in memory over the loaded index; very large libraries (tens of thousands of files) have not been measured yet.

## D-015 Program change keeps the old instrument until the new one loads (Phase 5)

- **Decision:** a program change that resolves to an ON_DEMAND entry starts a background load; the channel keeps playing
  its current instrument until the new one is ready.
- **Consequences:** no silent gap or audio-thread stall. PERSISTENT entries load when they're mapped, so switching to them is instant.

## D-016 LSCP server port 8888, localhost only, off by default (Phase 7)

- **Decision:** the optional network control server listens on 127.0.0.1:8888 (configurable in Settings). It is off by default
  and is never bound to other interfaces.
- **Consequences:** existing LSCP clients can connect locally; nothing is exposed to the network.

## D-017 Optional link-time optimisation (Phase 8)

- **Decision:** CMake option `LINUS_LTO` (default OFF) adds JUCE's recommended LTO flags. Release builds in CI can switch it on.
- **Consequences:** local builds stay fast; LTO links take several minutes.

## D-018 JACK on Linux development builds (Phase 8)

- **Decision:** Linux builds enable `JUCE_JACK=1` (libjack is loaded at run time). Windows builds are unaffected.
- **Consequences:** the Linux standalone can run against a JACK server, which is also how the documentation screenshots are
  taken with live audio under Xvfb.
