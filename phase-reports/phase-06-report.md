# Phase 06 Report — Instrument management: maps, library, favourites

| Field | Value |
|---|---|
| Status | ☐ Not started · ☐ In progress · ☑ Done |
| Date completed | 2026-12-20 |
| Git tag / commit | `phase-06` (tag to be created by the owner) / `71707b8` |
| Agent / author | Claude (Anthropic) for SannyGrooves |
| Time spent | Phases 1–8 were built in one continuous session at the owner's request ("write complete app") |

## 1. Phase goal & scope

**Goal (from plan):** Bank/program switching, an instrument library with search, and favourites.

**Features in scope:** F-20, F-21, F-22 (see `features.md`)

**Scope changes agreed during the phase:** The owner asked for the complete application in one go, so phases were not stopped
for review between them, and no per-phase tags were pushed (the git proxy rejects tag pushes; see Phase 0).

## 2. Completed tasks

| Task | Files / modules | Commits | Notes |
| --- | --- | --- | --- |
| MIDI instrument maps, load modes, program-change FIFO | src/library/InstrumentMaps.*, Engine | 71707b8 | D-015 |
| JSON instrument library: folders, scan modes, background jobs, search | src/library/InstrumentLibrary.* | 71707b8 | D-014 |
| Favourites (XML) | InstrumentLibrary.* | 71707b8 |  |
| Browser UI: Library, Favourites and Maps tabs | src/ui/Browser.* | 71707b8 | screenshots |

## 3. Features implemented

| Feature | Status | Evidence (test name, screenshot, measurement) | Notes |
| --- | --- | --- | --- |
| F-20 | ✅ | `MIDI instrument maps and program changes` |  |
| F-21 | ✅ | `Library scan modes`, `Library search (...)`, `Library folders and instrument operations` |  |
| F-22 | ✅ | `Favourites` |  |

## 4. Acceptance criteria

| # | Criterion | Result | Evidence |
| --- | --- | --- | --- |
| 1 | Program change switches per map; NONE ignores; deleted map falls back to NONE | ✅ | `MIDI instrument maps and program changes` |
| 2 | Load-mode memory behaviour verified | ✅ | same test (ON_DEMAND frees, HOLD keeps, PERSISTENT preloads) |
| 3 | 1,000-instrument background scan with progress; UI responsive; time recorded | ✅ | 46 ms for 1 000 SFZ files in 20 folders (background job) |
| 4 | F-21 search examples return expected results | ✅ | search test; regex `instrument9.*` → 111 hits over 1 000 |
| 5 | Maps and favourites survive save/restore | ✅ | `Sessions round-trip everything`, `Favourites` |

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
| Background scan, 1 000 SFZ files | 46 ms | files in OS cache, Linux dev container, Intel Xeon @ 2.10 GHz, 2 cores, GCC 13, Release |
| Regex search over 1 000 entries | 2.1 ms | same |

## 7. Sources used (clean-room record)

| Document / spec | URL | Used for |
| --- | --- | --- |
| features.md (own analysis of LinuxSampler documentation) | repo | feature behaviour |
| LSCP 1.7 specification | https://www.linuxsampler.org/api/lscp-1.7.html | command semantics, result codes |


Confirmation: ☑ No LinuxSampler / libgig / gigedit / JSampler / QSampler source code was read or copied.

## 8. Decisions made

| DECISIONS.md entry | Summary |
| --- | --- |
| D-014 | JSON library instead of SQLite |
| D-015 | Program change keeps the old instrument until the new one is loaded |

## 9. Deviations from plan and why

SQLite replaced by JSON (D-014). LSCP `*_DB_INSTRUMENT*` commands reply ERR; the library is managed in the UI.

## 10. Known bugs / tech debt

| ID | Description | Severity | Planned fix (phase) |
| --- | --- | --- | --- |
| P6-1 | Library not reachable through LSCP DB commands | Low | after 1.0 |
| P6-2 | Scans of very large libraries (50 000+ files) not measured | Low | owner |

## 11. Risks & open questions

None.

## 12. Go / no-go for Phase 07

- Recommendation: ☑ Go
- Owner decision (filled in by owner): ☐ Approved · ☐ Changes requested — date:
