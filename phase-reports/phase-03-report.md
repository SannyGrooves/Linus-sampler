# Phase 03 Report — Disk streaming

| Field | Value |
|---|---|
| Status | ☐ Not started · ☐ In progress · ☑ Done |
| Date completed | 2026-12-20 |
| Git tag / commit | `phase-03` (tag to be created by the owner) / `71707b8` |
| Agent / author | Claude (Anthropic) for SannyGrooves |
| Time spent | Phases 1–8 were built in one continuous session at the owner's request ("write complete app") |

## 1. Phase goal & scope

**Goal (from plan):** Play instruments larger than RAM by preloading sample heads and streaming the rest.

**Features in scope:** F-07, F-08, F-03 (see `features.md`)

**Scope changes agreed during the phase:** The owner asked for the complete application in one go, so phases were not stopped
for review between them, and no per-phase tags were pushed (the git proxy rejects tag pushes; see Phase 0).

## 2. Completed tasks

| Task | Files / modules | Commits | Notes |
| --- | --- | --- | --- |
| Preload 32 768 frames, stream beyond 262 144 frames | src/engine/SampleData.* | 71707b8 | D-010 |
| DiskStreamer thread, 16 384-frame ring buffers, stream limit | src/engine/DiskStreamer.* | 71707b8 |  |
| Underrun prediction and early fade | src/engine/Engine.cpp (renderVoice) | 71707b8 | KI-2 |
| Process-wide sample pool shared by instances | SamplePool | 71707b8 | F-03 |

## 3. Features implemented

| Feature | Status | Evidence (test name, screenshot, measurement) | Notes |
| --- | --- | --- | --- |
| F-07 | ✅ | `Disk streaming plays long samples identically to RAM playback`, `Stream limit...` |  |
| F-08 | ✅ | stream limit setting + `[.bench]` streamed voices |  |
| F-03 | ✅ | `Plugin instances share sample memory` |  |

## 4. Acceptance criteria

| # | Criterion | Result | Evidence |
| --- | --- | --- | --- |
| 1 | ≥ 4 GB generated library plays; RAM ≈ preload + buffers | ❌ not run | the dev container has neither the disk space nor the time for a 4 GB library; RAM per stream is 16 384 frames × 2 ch × 4 B = 128 KB + 32 768-frame head per sample. Owner to run on Windows. |
| 2 | 200 streamed voices from SSD without underruns, or measured limit | 🟡 | 128 streamed voices paced at real time: 0 underruns at 11.6 % of one core (files in OS cache, not a cold SSD) |
| 3 | Throttled-disk test: clean fade-outs, underrun counter, no crash (KI-2) | ✅ | `A slow disk makes voices fade out cleanly and counts underruns` |
| 4 | Two plugin instances share sample memory | ✅ | `Plugin instances share sample memory` (same SampleData pointer) |
| 5 | Allocation guard still 0 | ✅ | allocation test covers streaming voices |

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

| Metric | Value | Conditions |
| --- | --- | --- |
| CPU % (one core), 64 / 128 streamed voices | 6.3 / 11.6 % | real-time paced, 8 s, 16 × 15 s files, Linux dev container, Intel Xeon @ 2.10 GHz, 2 cores, GCC 13, Release |
| Underruns | 0 / 0 | same |
| Memory per active stream | 128 KB ring buffer | 16 384 stereo float frames |

## 7. Sources used (clean-room record)

| Document / spec | URL | Used for |
| --- | --- | --- |
| features.md (own analysis of LinuxSampler documentation) | repo | feature behaviour |
| LSCP 1.7 specification | https://www.linuxsampler.org/api/lscp-1.7.html | command semantics, result codes |


Confirmation: ☑ No LinuxSampler / libgig / gigedit / JSampler / QSampler source code was read or copied.

## 8. Decisions made

| DECISIONS.md entry | Summary |
| --- | --- |
| D-010 | Preload size, streaming threshold, looped and SF2 samples in RAM |

## 9. Deviations from plan and why

Criterion 1 is not run here (see table). Looped samples always stay in RAM, which keeps loop playback simple and glitch-free.

## 10. Known bugs / tech debt

| ID | Description | Severity | Planned fix (phase) |
| --- | --- | --- | --- |
| P3-1 | Cold-cache SSD/HDD numbers not measured | Medium | owner, on Windows |
| P3-2 | Looped long samples are not streamed | Low | after 1.0 |

## 11. Risks & open questions

Real-world disk behaviour on Windows (antivirus scanning, cold cache) needs measuring with a large library.

## 12. Go / no-go for Phase 04

- Recommendation: ☑ Go with conditions — run criterion 1 and 2 on Windows hardware
- Owner decision (filled in by owner): ☐ Approved · ☐ Changes requested — date:
