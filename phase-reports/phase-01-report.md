# Phase 01 Report — Engine core: voices, RAM playback, voice limit

| Field | Value |
|---|---|
| Status | ☐ Not started · ☐ In progress · ☑ Done |
| Date completed | 2026-12-20 |
| Git tag / commit | `phase-01` (tag to be created by the owner) / `71707b8` |
| Agent / author | Claude (Anthropic) for SannyGrooves |
| Time spent | Phases 1–8 were built in one continuous session at the owner's request ("write complete app") |

## 1. Phase goal & scope

**Goal (from plan):** Play a WAV-based test instrument polyphonically from MIDI, real-time safe.

**Features in scope:** F-08, F-01, F-28 (see `features.md`)

**Scope changes agreed during the phase:** The owner asked for the complete application in one go, so phases were not stopped
for review between them, and no per-phase tags were pushed (the git proxy rejects tag pushes; see Phase 0).

## 2. Completed tasks

| Task | Files / modules | Commits | Notes |
| --- | --- | --- | --- |
| Fixed voice pool (320), voice limit 1–256, stealing order | src/engine/Engine.*, Voice.h, Types.h | 71707b8 | D-008 |
| Hermite/linear interpolation, AHDSR, SVF filter, loops | src/engine/Voice.h, Engine.cpp | 71707b8 |  |
| Command API and result codes (OK/WRN/ERR like LSCP) | src/control/Sampler.* | 71707b8 | F-28 |
| Telemetry: voices, peak voices, stolen voices | Engine.h atomics, header LCD | 71707b8 |  |

## 3. Features implemented

| Feature | Status | Evidence (test name, screenshot, measurement) | Notes |
| --- | --- | --- | --- |
| F-08 | ✅ | `Voice limit is honoured and stealing doesn't click`, `Voice limit with many notes` | limit 1–256 |
| F-01 | ✅ | `A note plays the sample at the right pitch`, `Velocity scales the level...` | engine is format-agnostic |
| F-28 | ✅ | `LSCP commands` (GET/SET VOICES, TOTAL_VOICE_COUNT) | command layer shared by UI and LSCP |

## 4. Acceptance criteria

| # | Criterion | Result | Evidence |
| --- | --- | --- | --- |
| 1 | 128 voices @ 48 kHz / 128 samples without dropouts; CPU recorded | ✅ | 9.8 % of one core with cubic interpolation (§6) |
| 2 | Voice limit honoured; stealing click-free | ✅ | max sample step stays under the click threshold in the stealing test |
| 3 | Allocation guard: 0 audio-thread allocations | ✅ | `The audio thread never allocates (...)` |
| 4 | Golden render matches reference (tolerance documented) | ✅ | max abs difference < 2e-3 per sample against a 32-bit float reference (`kMaxAbsDiff`) |
| 5 | pluginval + VST3 validator still pass | ✅ / CI | pluginval SUCCESS locally; validator in Windows CI |

## 5. Test & validation results

| Check | Result | Details |
| --- | --- | --- |
| Build Debug / Release | ✅ | Linux Release locally; Windows Debug + Release in CI |
| Unit tests (passed / total) | ✅ 47 / 47 | Windows Release + Debug and Linux in CI; 788 assertions locally |
| Integration tests | ✅ | see criteria table |
| Golden render tests | ✅ | `Golden render of the demo phrase matches the reference` |
| Allocation guard (audio-thread allocations) | ✅ 0 | `The audio thread never allocates (playing, stealing, loading, CC, program change)` |
| pluginval (strictness 10) | ✅ SUCCESS | Windows Release + Debug in CI, and Linux locally |
| VST3 validator | ✅ 47 passed, 0 failed | Windows Release + Debug in CI |
| DAW smoke test (which DAW) | ⏳ owner | needs a Windows machine with a DAW |
| CI run (link) | ✅ [run 50688841946](https://github.com/SannyGrooves/Linus-sampler/actions/runs/50688841946) | GitHub Actions `build` workflow |

```text
$ xvfb-run -a ./build/tests/LinusTests
All tests passed (788 assertions in 47 test cases)
$ pluginval --strictness-level 10 --validate-in-process --validate "Linus Sampler.vst3"
...
SUCCESS
```

## 6. Performance numbers

| Metric | Value | Conditions (sample rate, buffer, machine) |
| --- | --- | --- |
| CPU % (one core), 32 / 64 / 128 / 256 voices, cubic | 2.8 / 5.4 / 9.8 / 19.6 % | 48 kHz, 128 samples, looped RAM sample, Linux dev container, Intel Xeon @ 2.10 GHz, 2 cores, GCC 13, Release |
| CPU % (one core), 128 / 256 voices, linear | 5.9 / 10.6 % | same |
| Max voices without dropouts | 256 (the engine maximum) at 19.6 % of one core | offline render, `[.bench]` |

## 7. Sources used (clean-room record)

| Document / spec | URL | Used for |
| --- | --- | --- |
| features.md (own analysis of LinuxSampler documentation) | repo | feature behaviour |
| LSCP 1.7 specification | https://www.linuxsampler.org/api/lscp-1.7.html | command semantics, result codes |


Confirmation: ☑ No LinuxSampler / libgig / gigedit / JSampler / QSampler source code was read or copied.

## 8. Decisions made

| DECISIONS.md entry | Summary |
| --- | --- |
| D-008 | Voice stealing order: released → same channel → oldest, 5 ms fade |

## 9. Deviations from plan and why

None in behaviour. The golden reference is now stored as 32-bit float: the first 24-bit reference clipped peaks above 1.0.

## 10. Known bugs / tech debt

| ID | Description | Severity | Planned fix (phase) |
| --- | --- | --- | --- |
| P1-1 | No per-voice pitch/filter modulation (LFO, mod envelope) yet | Low | after 1.0 |

## 11. Risks & open questions

CPU numbers come from a Linux container; a Windows run on the owner's machine is still to be recorded.

## 12. Go / no-go for Phase 02

- Recommendation: ☑ Go
- Owner decision (filled in by owner): ☐ Approved · ☐ Changes requested — date:
