# Phase 00 Report — Project setup, licensing & CI

| Field | Value |
|---|---|
| Status | ☑ Done (2 criteria need the owner on a Windows machine, see §4) |
| Date completed | 2026-12-18 |
| Git tag / commit | `phase-00` → commit `2f78793` (tag must be created by the owner: tag pushes are blocked from the agent environment) |
| Agent / author | Claude (coding agent) for SannyGrooves |
| Time spent | ≈ 1 h 15 min wall clock (most of it build and CI time) |

## 0. Phase-specific: licensing & reference machine

| Item | Decision / value | Source checked (URL + date) |
|---|---|---|
| JUCE licence (AGPLv3 or JUCE licence tier) | **OPEN — owner decision.** Repo is private; nothing distributed yet. Options written up in `docs/LICENSING.md`. | JUCE forum / juce.com licence pages, 2026-12-18 |
| VST3 SDK licence | MIT (since VST 3.8, Oct 2025); SDK headers come with JUCE 8.0.15; validator built from `v3.8.1_build_84` | Steinberg VST3 dev portal + press release 2025-10-29, checked 2026-12-18 |
| ASIO SDK (used? which licence?) | **Not used yet** (`JUCE_ASIO=0`); available under GPLv3 or Steinberg proprietary. Decide by Phase 9. | Steinberg announcement Oct 2025, checked 2026-12-18 |
| Other dependencies | Catch2 v3.16.1 (BSL-1.0, tests only); pluginval v1.0.4 (GPLv3, CI tool only) | GitHub release pages, 2026-12-18 |

Reference machines (Phase 0 has nothing to measure yet; performance machine to be chosen by the owner before Phase 1):

- Local dev: Linux (Ubuntu 24.04) VM, Intel Xeon @ 2.10 GHz, 2 cores, 7 GB RAM, no audio device.
- CI: GitHub-hosted `windows-latest` (MSVC, VS 2022 toolset) and `ubuntu-24.04` runners.

## 1. Phase goal & scope

**Goal (from plan):** An empty but correct VST3 + standalone instrument that builds and validates in CI.

**Features in scope:** F-02, F-03 (see `features.md`)

**Scope changes agreed during the phase:**

- Product name set to **Linus Sampler** instead of the working title "OpenStream Sampler" (D-001), following the repo name.
- Added a Linux build of the same project for local development (D-005). Windows binaries remain the product.

## 2. Completed tasks

| Task | Files / modules | Commits | Notes |
|---|---|---|---|
| CMake project, pinned JUCE 8.0.15, VST3 + Standalone, synth, MIDI in | `CMakeLists.txt`, `VERSION`, `cmake/CompilerWarnings.cmake` | a157b54 | Options: `PRODUCT_NAME`, `BUILD_TESTS`, `ENABLE_LSCP_SERVER`, `ASIO_SDK_DIR`, `LINUS_NUM_AUX_STEREO`; static MSVC runtime (D-003) |
| Processor: bus layout, silent output, versioned state | `src/plugin/PluginProcessor.*` | a157b54 | Main stereo + 7 aux stereo (disabled) (D-004); state root `LinusSamplerState`, `stateVersion=1` |
| Minimal resizable editor | `src/plugin/PluginEditor.*` | a157b54 | Shows name + version; screenshot below |
| Catch2 tests + allocation guard | `tests/` | a157b54 | Replaces global new/delete in the test exe (D-006) |
| GitHub Actions CI | `.github/workflows/build.yml` | a157b54, 103e666 | Windows Release + Debug: build, ctest, pluginval 10, VST3 validator, artifacts. Linux: build, ctest, pluginval 10 |
| Docs | `docs/LICENSING.md`, `docs/DECISIONS.md`, `docs/ARCHITECTURE.md` | a157b54 | |

![Phase 0 standalone (Linux build, Xvfb)](../docs/screenshots/phase-00-standalone-linux.png)

## 3. Features implemented

| Feature | Status | Evidence (test name, screenshot, measurement) | Notes |
|---|---|---|---|
| F-02 | 🟡 Shell only | `Linus Sampler.exe` built in CI; Linux standalone starts and renders (screenshot) | Audio/MIDI settings dialog is JUCE's built-in one; needs a manual check on Windows. ASIO off until licence decision. |
| F-03 | 🟡 Shell only | `Linus Sampler.vst3` passes pluginval 10 + Steinberg validator on Windows | Shared sample pool comes in Phase 3. |

## 4. Acceptance criteria

| # | Criterion | Result | Evidence |
|---|---|---|---|
| 1 | `cmake --build` produces `Linus Sampler.vst3` and `Linus Sampler.exe` (Release + Debug) | ✅ | CI run 50268045177: artifacts `LinusSampler-windows-x64-Release` (5.9 MB) and `-Debug` (12.1 MB); both are PE32+ x86-64 (checked with `file`) |
| 2 | pluginval strictness 10: pass. VST3 validator: 0 errors | ✅ | Windows Release + Debug: pluginval exit code 0, `SUCCESS`, 25/25 test groups. Steinberg validator: **47 passed, 0 failed** (both configs). Linux: pluginval `SUCCESS` |
| 3 | Standalone opens, shows audio/MIDI settings, outputs silence, closes cleanly | 🟡 | Linux: opens, renders, runs, closes on SIGINT (screenshot). Silence verified by unit test. **Windows run + settings dialog: owner to check** (no Windows desktop in this environment) |
| 4 | Plugin loads in at least one DAW on Windows | ❌ pending | Not possible here. pluginval and the Steinberg validator both host the plugin successfully. **Owner: load in Reaper and tick this off.** |
| 5 | CI is green and artifacts download | ✅ | Run 50268045177: all 3 jobs green; artifacts downloaded and inspected |
| 6 | Licensing decision recorded | 🟡 | Facts recorded in `docs/LICENSING.md`; **JUCE licence choice is the owner's (OPEN)** |

## 5. Test & validation results

| Check | Result | Details |
|---|---|---|
| Build Debug / Release | ✅ | Windows (MSVC) Debug + Release; Linux (GCC 13) Release. No compiler warnings in project code |
| Unit tests (passed / total) | ✅ 8 / 8 | Windows Debug, Windows Release, Linux |
| Integration tests | n/a | None yet |
| Golden render tests | n/a | None yet (Phase 1) |
| Allocation guard (audio-thread allocations) | ✅ 0 | `processBlock outputs silence without allocating` (100 blocks × 512 frames, with MIDI) |
| pluginval (strictness 10) | ✅ | Windows Release/Debug, Linux: `SUCCESS`, exit 0 |
| VST3 validator | ✅ | 47 passed, 0 failed (Windows Release + Debug) |
| DAW smoke test | ❌ pending | Owner, on Windows |
| CI run (link) | ✅ | https://github.com/SannyGrooves/Linus-sampler/actions/runs/50268045177 |

```text
ctest (Linux):     100% tests passed, 0 tests failed out of 8
ctest (Windows):   100% tests passed out of 8          (Release and Debug)
pluginval:         Strictness level: 10 ... SUCCESS    pluginval exit code: 0
VST3 validator:    Result: 47 tests passed, 0 tests failed
```

pluginval test groups run (all completed): scan, open (cold/warm), plugin info, programs, editor, open editor whilst
processing, audio processing, non-releasing audio processing, plugin state, state restoration, automation,
editor automation, automatable parameters, parameters, parameter thread safety, background thread state,
basic bus, listing buses, enabling all buses, disabling non-main buses, restoring default layout, fuzz parameters,
vst3 validator.

## 6. Performance numbers

Nothing to measure yet (silent processor). Baselines start in Phase 1.

| Metric | Value | Conditions |
|---|---|---|
| CI duration | Windows Release ≈ 20 min, Debug ≈ 6 min, Linux ≈ 7.5 min | GitHub-hosted runners, warm caches |
| Release binary size | VST3 DLL 6.2 MB, standalone exe 7.3 MB | MSVC, static runtime |

## 7. Sources used (clean-room record)

| Document / spec | URL | Used for |
|---|---|---|
| JUCE 8 CMake API docs | https://github.com/juce-framework/JUCE/blob/master/docs/CMake%20API.md | Project setup |
| pluginval README | https://github.com/Tracktion/pluginval | CI validation flags |
| Steinberg VST3 SDK | https://github.com/steinbergmedia/vst3sdk | Building the validator |

Confirmation: ☑ No LinuxSampler / libgig / gigedit / JSampler / QSampler source code was read or copied.

## 8. Decisions made

| DECISIONS.md entry | Summary |
|---|---|
| D-001 | Product name "Linus Sampler"; plugin code `Lnsm`, manufacturer `Sgrv` (don't change after release) |
| D-002 | JUCE 8.0.15 + Catch2 v3.16.1 pinned via FetchContent |
| D-003 | Static MSVC runtime |
| D-004 | Main stereo + 7 aux stereo buses, aux disabled by default |
| D-005 | Linux dev build alongside Windows CI |
| D-006 | Allocation guard by replacing global new/delete in the test exe |

## 9. Deviations from plan and why

- **Windows checks run in CI, not on a desktop.** This environment is Linux-only, so DAW loading and the standalone
  settings dialog on Windows are left to the owner (criteria 3–4).
- **First CI run reported a false pluginval pass on Windows.** PowerShell didn't wait for `pluginval.exe` (a GUI-subsystem
  app); the log stopped mid-run. Fixed in 103e666 (`Start-Process -Wait`, exit code + `SUCCESS` marker check).
  Run 50268045177 is the genuine pass.
- **Allocation-guard test rewritten:** the Release optimiser elided a `make_unique`/`reset` pair, so the guard tests now
  call `::operator new/delete` explicitly.

## 10. Known bugs / tech debt

| ID | Description | Severity | Planned fix (phase) |
|---|---|---|---|
| TD-0.1 | Name "Linus Sampler" is close to "LinuxSampler"; review before public release | Low | Phase 9 |
| TD-0.2 | ASIO not enabled (licence decision pending) | Medium | Phase 9 at the latest |
| TD-0.3 | Windows Release CI job takes ≈ 20 min (LTO + cold caches); could add ccache/sccache | Low | When it hurts |

## 11. Risks & open questions

- **JUCE licence (owner):** AGPLv3 (open source) or a JUCE licence tier. Affects whether ASIO can be GPLv3.
- **Reference machine for performance targets:** the owner should name a Windows machine + audio interface for Phase 1+ measurements.
- **GIG format** remains gated for Phase 2 (development-prompt §3.1).

## 12. Go / no-go for Phase 01

- Recommendation: ☑ Go with conditions
- Conditions / what's needed from the owner:
  1. Load `Linus Sampler.vst3` (CI artifact) in Reaper on Windows and open `Linus Sampler.exe` → tick criteria 3 and 4.
  2. Choose the JUCE licence route (or confirm "decide later, repo stays private").
  3. Name the reference machine for performance numbers (optional for Phase 1 start).
- Owner decision (filled in by owner): ☐ Approved · ☐ Changes requested — date:
