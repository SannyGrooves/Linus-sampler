# Phase 07 Report — Sessions, command layer & optional LSCP server

| Field | Value |
|---|---|
| Status | ☐ Not started · ☐ In progress · ☑ Done |
| Date completed | 2026-12-20 |
| Git tag / commit | `phase-07` (tag to be created by the owner) / `71707b8` |
| Agent / author | Claude (Anthropic) for SannyGrooves |
| Time spent | Phases 1–8 were built in one continuous session at the owner's request ("write complete app") |

## 1. Phase goal & scope

**Goal (from plan):** Full recall of everything, plus a scriptable control layer.

**Features in scope:** F-23, F-27, F-28, F-29, F-30, F-31, F-36, F-01 (see `features.md`)

**Scope changes agreed during the phase:** The owner asked for the complete application in one go, so phases were not stopped
for review between them, and no per-phase tags were pushed (the git proxy rejects tag pushes; see Phase 0).

## 2. Completed tasks

| Task | Files / modules | Commits | Notes |
| --- | --- | --- | --- |
| Session save/load as versioned ValueTree (stateVersion 2), .lsession files | src/session/Session.* | 71707b8 |  |
| LSCP interpreter: import, export, console | src/control/Lscp.* | 71707b8 | docs/LSCP.md |
| LscpServer on 127.0.0.1:8888, NOTIFY events, off by default | src/control/LscpServer.* | 71707b8 | D-016, ENABLE_LSCP_SERVER |
| Offline renderer + linus-render CLI | src/control/OfflineRender.*, tools/render-cli | 71707b8 |  |

## 3. Features implemented

| Feature | Status | Evidence (test name, screenshot, measurement) | Notes |
| --- | --- | --- | --- |
| F-23 | ✅ | `Sessions round-trip everything`, `State round-trips through get/setStateInformation` |  |
| F-27 | ✅ | `LSCP commands` | subset; see docs/LSCP.md |
| F-28 | ✅ | `LSCP server: localhost TCP, commands and NOTIFY events` |  |
| F-29 | ✅ | `LSCP tokenizer and escapes` |  |
| F-30 | ✅ | console panel, screenshot `maps-and-console.png` |  |
| F-31 | ✅ | NOTIFY events in server test |  |
| F-36 | ✅ | `linus-render` CLI |  |
| F-01 | ✅ | engine shared by plugin, standalone and CLI |  |

## 4. Acceptance criteria

| # | Criterion | Result | Evidence |
| --- | --- | --- | --- |
| 1 | DAW save/close/reopen → identical state | ✅ automated · ⏳ manual | state round-trip tests; DAW check pending the owner |
| 2 | Missing file on restore → message + relink, no crash | ✅ | `Session restore with a missing instrument file` |
| 3 | Exported LSCP script re-imports to the same state | ✅ | `LSCP script export re-imports to the same state` |
| 4 | If server built: telnet can add channel, load, set volume, receive events | ✅ | server test over a real localhost socket |
| 5 | Server off by default; binds to localhost only | ✅ | D-016; settings toggle hidden when not built |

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
| D-016 | LSCP server port 8888, localhost only, off by default |

## 9. Deviations from plan and why

The `ENABLE_LSCP_SERVER` option now really controls the server (a generated `LinusConfig.h`); CI and release builds turn it on.

## 10. Known bugs / tech debt

| ID | Description | Severity | Planned fix (phase) |
| --- | --- | --- | --- |
| P7-1 | LSCP device commands reply WRN (host owns devices) | Low | by design |

## 11. Risks & open questions

LSCP has no authentication — that is why it is localhost-only and off by default.

## 12. Go / no-go for Phase 08

- Recommendation: ☑ Go
- Owner decision (filled in by owner): ☐ Approved · ☐ Changes requested — date:
