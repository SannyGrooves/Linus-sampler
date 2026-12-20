# Phase 02 Report — Instrument formats & background loading

| Field | Value |
|---|---|
| Status | ☐ Not started · ☐ In progress · ☑ Done |
| Date completed | 2026-12-20 |
| Git tag / commit | `phase-02` (tag to be created by the owner) / `71707b8` |
| Agent / author | Claude (Anthropic) for SannyGrooves |
| Time spent | Phases 1–8 were built in one continuous session at the owner's request ("write complete app") |

## 1. Phase goal & scope

**Goal (from plan):** Load SFZ, then SF2, then (gated) GIG instruments in the background with progress.

**Features in scope:** F-06, F-09, F-13, F-29 (see `features.md`)

**Scope changes agreed during the phase:** The owner asked for the complete application in one go, so phases were not stopped
for review between them, and no per-phase tags were pushed (the git proxy rejects tag pushes; see Phase 0).

## 2. Completed tasks

| Task | Files / modules | Commits | Notes |
| --- | --- | --- | --- |
| SFZ parser: headers, #define/#include, inheritance, opcode subset | src/formats/SfzLoader.cpp | 71707b8 | D-009 |
| SF2 2.04 RIFF parser written from the spec | src/formats/Sf2Loader.cpp | 71707b8 | D-009 |
| GIG loader stub with clear error | src/formats/FormatRegistry.cpp | 71707b8 | D-011 |
| Background loading on a thread pool, completion queue, progress | src/control/Sampler.cpp | 71707b8 |  |
| Generated demo content (4 SFZ + 1 SF2) | src/content/DemoContent.* | 71707b8 | no third-party samples |

## 3. Features implemented

| Feature | Status | Evidence (test name, screenshot, measurement) | Notes |
| --- | --- | --- | --- |
| F-06 | ✅ SFZ, SF2 · ❌ GIG (deferred) | `SFZ: opcodes, inheritance...`, `SF2: presets, zones...`, `GIG files report...` | D-011 |
| F-09 | ✅ | `Instrument features: release triggers, keyswitches, round robin, exclusive groups` |  |
| F-13 | ✅ | `Background loading: progress, completion, and no glitch on other channels` |  |
| F-29 | ✅ | `Non-ASCII paths load` |  |

## 4. Acceptance criteria

| # | Criterion | Result | Evidence |
| --- | --- | --- | --- |
| 1 | SFZ and SF2 fixtures load and render correctly | ✅ | format tests + golden render (demo Keys and Drums) |
| 2 | Multi-instrument files list all instruments; index N loads N | ✅ | `SF2: presets, zones...` (3 presets incl. bank 128) |
| 3 | Loading while another channel plays causes no glitch (KI-1) | ✅ | background-loading test; `Adding and removing channels during playback...` (bit-identical output) |
| 4 | Corrupt/unsupported file → error, no crash, no partial state | ✅ | `Corrupt and unsupported files fail cleanly` |
| 5 | Non-ASCII paths load | ✅ | `Non-ASCII paths load` |
| 6 | GIG implemented with approved sources, or explicitly deferred | ✅ deferred | D-011; waiting for the owner to approve sources |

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
| Load time, Demo Keys (SFZ, 22 regions) | 51.7 ms | modal, files in OS cache, Linux dev container, Intel Xeon @ 2.10 GHz, 2 cores, GCC 13, Release |
| Load time, Demo Strings (SFZ, 16 regions) | 25.2 ms | same |
| Load time, Demo Set preset 0 (SF2, small file) | 0.2 ms | same |
| RSS before / after three loads | 13.0 / 50.4 MB | includes JUCE GUI initialisation |

## 7. Sources used (clean-room record)

| Document / spec | URL | Used for |
| --- | --- | --- |
| features.md (own analysis of LinuxSampler documentation) | repo | feature behaviour |
| LSCP 1.7 specification | https://www.linuxsampler.org/api/lscp-1.7.html | command semantics, result codes |


Confirmation: ☑ No LinuxSampler / libgig / gigedit / JSampler / QSampler source code was read or copied.

## 8. Decisions made

| DECISIONS.md entry | Summary |
| --- | --- |
| D-009 | SFZ opcode and SF2 generator subsets |
| D-011 | GIG deferred until sources are approved |

## 9. Deviations from plan and why

GIG is deferred (allowed by the plan's gate). SF2 modulators are parsed but not applied.

## 10. Known bugs / tech debt

| ID | Description | Severity | Planned fix (phase) |
| --- | --- | --- | --- |
| P2-0 | Fixed: on Windows, demo sample names were garbled by `String::formatted` with `%s` (wide printf); found by Windows CI, fixed in 71707b8, now covered by the demo-content test | — | done |
| P2-1 | SF2 modulators ignored | Medium | after 1.0 |
| P2-2 | SFZ opcodes outside the subset are skipped with a warning | Low | ongoing |

## 11. Risks & open questions

Owner: approve or reject documentation sources for GIG support.

## 12. Go / no-go for Phase 03

- Recommendation: ☑ Go
- Owner decision (filled in by owner): ☐ Approved · ☐ Changes requested — date:
