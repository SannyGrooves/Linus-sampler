# Phase 04 Report — Multi-channel engine, routing & mixer

| Field | Value |
|---|---|
| Status | ☐ Not started · ☐ In progress · ☑ Done |
| Date completed | 2026-12-20 |
| Git tag / commit | `phase-04` (tag to be created by the owner) / `71707b8` |
| Agent / author | Claude (Anthropic) for SannyGrooves |
| Time spent | Phases 1–8 were built in one continuous session at the owner's request ("write complete app") |

## 1. Phase goal & scope

**Goal (from plan):** LinuxSampler-style sampler channels with full MIDI and audio routing.

**Features in scope:** F-12, F-14, F-15, F-16, F-17, F-10, F-11 (see `features.md`)

**Scope changes agreed during the phase:** The owner asked for the complete application in one go, so phases were not stopped
for review between them, and no per-phase tags were pushed (the git proxy rejects tag pushes; see Phase 0).

## 2. Completed tasks

| Task | Files / modules | Commits | Notes |
| --- | --- | --- | --- |
| 16 channels with MIDI channel filter (Omni/1–16) | Engine, Sampler | 71707b8 |  |
| 8 stereo output buses (main + 7 aux), disabled-bus fallback to main | PluginProcessor, Engine::mixAndRoute | 71707b8 |  |
| Volume, mute, solo, MUTED_BY_SOLO | Engine, ChannelRack | 71707b8 |  |
| Add/remove channels while playing (delayed delete) | Sampler graveyard | 71707b8 |  |

## 3. Features implemented

| Feature | Status | Evidence (test name, screenshot, measurement) | Notes |
| --- | --- | --- | --- |
| F-12 | ✅ | `Adding and removing channels during playback leaves other channels untouched` |  |
| F-14 | ✅ | `Channels follow their MIDI channel and output bus` |  |
| F-15 | ✅ | `Processor exposes main stereo out plus disabled aux buses`, `Bus layout rules` |  |
| F-16 | ✅ | `Mute, solo and MUTED_BY_SOLO` |  |
| F-17 | ✅ | master volume (`GET/SET VOLUME`), header slider |  |
| F-10 | ✅ | channel strip UI, screenshot `docs/screenshots/main-window.png` |  |
| F-11 | ✅ | voice/stream counters in header and strips |  |

## 4. Acceptance criteria

| # | Criterion | Result | Evidence |
| --- | --- | --- | --- |
| 1 | 16 channels on 16 MIDI channels to different bus pairs | 🟡 | integration test covers channel filtering and bus routing; DAW check pending the owner |
| 2 | Solo/mute logic incl. MUTED_BY_SOLO | ✅ | `Mute, solo and MUTED_BY_SOLO` |
| 3 | Add/remove channels during playback: no dropouts (KI-1) | ✅ | output is bit-identical to a render without the churn |
| 4 | pluginval + VST3 validator pass with aux buses on and off | 🟡 | pluginval runs the default layout and its bus-layout tests; an explicit all-aux-enabled run is not yet in CI |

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
| — | Disabled aux bus falls back to main (documented in the user manual §7) |

## 9. Deviations from plan and why

None.

## 10. Known bugs / tech debt

| ID | Description | Severity | Planned fix (phase) |
| --- | --- | --- | --- |
| P4-1 | No explicit pluginval run with all aux buses enabled | Low | Phase 9 |

## 11. Risks & open questions

Some hosts handle disabled buses differently; check in at least two DAWs.

## 12. Go / no-go for Phase 05

- Recommendation: ☑ Go
- Owner decision (filled in by owner): ☐ Approved · ☐ Changes requested — date:
