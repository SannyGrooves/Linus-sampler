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
