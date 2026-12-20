# Phase 05 Report — FX sends & send-effect chains

| Field | Value |
|---|---|
| Status | ☐ Not started · ☐ In progress · ☑ Done |
| Date completed | 2026-12-20 |
| Git tag / commit | `phase-05` (tag to be created by the owner) / `71707b8` |
| Agent / author | Claude (Anthropic) for SannyGrooves |
| Time spent | Phases 1–8 were built in one continuous session at the owner's request ("write complete app") |

## 1. Phase goal & scope

**Goal (from plan):** MIDI-controllable FX sends routed to aux outputs or internal effect chains.

**Features in scope:** F-18, F-19 (see `features.md`)

**Scope changes agreed during the phase:** The owner asked for the complete application in one go, so phases were not stopped
for review between them, and no per-phase tags were pushed (the git proxy rejects tag pushes; see Phase 0).

## 2. Completed tasks

| Task | Files / modules | Commits | Notes |
| --- | --- | --- | --- |
| Up to 4 FX sends per channel, post-fader, CC-controlled with ramps | Engine, Sampler | 71707b8 | D-012 |
| 4 chains × 4 slots; Reverb, Delay, Chorus, Compressor, EQ | src/fx/Effects.* | 71707b8 | D-013 |
| Deferred effect deletion (graveyard) | Sampler | 71707b8 | use-after-free protection |
| Effects window UI | src/ui/Dialogs.cpp | 71707b8 | screenshot `effects-dialog.png` |

## 3. Features implemented

| Feature | Status | Evidence (test name, screenshot, measurement) | Notes |
| --- | --- | --- | --- |
| F-18 | ✅ | `FX send level follows its MIDI controller smoothly` |  |
| F-19 | ✅ | `Send effect chains: order, entry position, in-use protection` | built-in effects instead of LADSPA (D-013) |

## 4. Acceptance criteria

| # | Criterion | Result | Evidence |
| --- | --- | --- | --- |
| 1 | CC 91 moves reverb send level smoothly | ✅ | send ramp test (max step bound) |
| 2 | Send routed to aux 2 appears on that host output | ✅ / 🟡 | engine test routes sends to buses; DAW check pending |
| 3 | 3-effect chain processes in order; entry at position 1 skips effect 0 | ✅ | chain test |
| 4 | Destroying an in-use effect returns an error | ✅ | chain test (in-use protection) |
| 5 | CPU cost of sends recorded | ✅ | §6 |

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
| 128 voices, 8 channels, no sends | 9.0–9.9 % of one core | 3 runs, 48 kHz, 128 samples, Linux dev container, Intel Xeon @ 2.10 GHz, 2 cores, GCC 13, Release |
| + 1 send/channel into a Reverb → Delay → Chorus chain | 9.6–10.6 % | same |
| + a 2nd send/channel straight to main | 9.6–9.8 % | same — cost of sends is within run-to-run noise (< 1 point) |

## 7. Sources used (clean-room record)

| Document / spec | URL | Used for |
| --- | --- | --- |
| features.md (own analysis of LinuxSampler documentation) | repo | feature behaviour |
| LSCP 1.7 specification | https://www.linuxsampler.org/api/lscp-1.7.html | command semantics, result codes |


Confirmation: ☑ No LinuxSampler / libgig / gigedit / JSampler / QSampler source code was read or copied.

## 8. Decisions made

| DECISIONS.md entry | Summary |
| --- | --- |
| D-012 | Sends are post-fader |
| D-013 | Built-in effects instead of LADSPA |

## 9. Deviations from plan and why

LADSPA/third-party effect hosting replaced by built-in effects (D-013).

## 10. Known bugs / tech debt

| ID | Description | Severity | Planned fix (phase) |
| --- | --- | --- | --- |
| P5-1 | No third-party effect hosting | Low | after 1.0 |

## 11. Risks & open questions

None.

## 12. Go / no-go for Phase 06

- Recommendation: ☑ Go
- Owner decision (filled in by owner): ☐ Approved · ☐ Changes requested — date:
