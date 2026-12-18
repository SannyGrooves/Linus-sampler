# Phase 00 Report — Project setup, licensing & CI

> Template: the coding agent fills this in at the end of Phase 00 (see `development-prompt.md` §5).
> Use real numbers and real command output. Mark anything not met as ❌ with an explanation.

| Field | Value |
|---|---|
| Status | ☐ Not started · ☐ In progress · ☐ Done |
| Date completed | |
| Git tag / commit | `phase-00` / |
| Agent / author | |
| Time spent | |

## 0. Phase-specific: licensing & reference machine

| Item | Decision / value | Source checked (URL + date) |
|---|---|---|
| JUCE licence (AGPLv3 or JUCE licence tier) | | |
| VST3 SDK licence | | |
| ASIO SDK (used? which licence?) | | |
| Other dependencies (name, version, licence) | | |

Reference machine: CPU · RAM · disk · Windows version · audio interface + driver · buffer/sample rate used for measurements.

## 1. Phase goal & scope

**Goal (from plan):** An empty but correct VST3 + standalone instrument that builds and validates in CI.

**Features in scope:** F-02, F-03 (see `features.md`)

**Scope changes agreed during the phase:**

## 2. Completed tasks

| Task | Files / modules | Commits | Notes |
|---|---|---|---|
| | | | |

## 3. Features implemented

| Feature | Status | Evidence (test name, screenshot, measurement) | Notes |
|---|---|---|---|
| F-02 | ☐ ✅ / 🟡 / ❌ | | |
| F-03 | ☐ ✅ / 🟡 / ❌ | | |

## 4. Acceptance criteria

| # | Criterion | Result | Evidence |
|---|---|---|---|
| 1 | `cmake --build` produces `OpenStream Sampler.vst3` and `OpenStream Sampler.exe` (Release + Debug) | ☐ ✅ / ❌ | |
| 2 | pluginval strictness 10: pass. VST3 validator: 0 errors | ☐ ✅ / ❌ | |
| 3 | Standalone opens, shows audio/MIDI settings, outputs silence, closes cleanly | ☐ ✅ / ❌ | |
| 4 | Plugin loads in at least one DAW on Windows | ☐ ✅ / ❌ | |
| 5 | CI is green and artifacts download | ☐ ✅ / ❌ | |
| 6 | Licensing decision recorded | ☐ ✅ / ❌ | |

## 5. Test & validation results

| Check | Result | Details |
|---|---|---|
| Build Debug / Release | | |
| Unit tests (passed / total) | | |
| Integration tests | | |
| Golden render tests | | |
| Allocation guard (audio-thread allocations) | | |
| pluginval (strictness 10) | | |
| VST3 validator | | |
| DAW smoke test (which DAW) | | |
| CI run (link) | | |

```text
# paste relevant command output (ctest summary, pluginval summary, validator summary)
```

## 6. Performance numbers

| Metric | Value | Conditions (sample rate, buffer, machine) |
|---|---|---|
| CPU % (one core) at N voices | | |
| Max voices without dropouts | | |
| Active disk streams / underruns | | |
| RAM (idle / with test instrument) | | |
| Latency (samples / ms) | | |
| Instrument load time | | |

## 7. Sources used (clean-room record)

| Document / spec | URL | Used for |
|---|---|---|
| | | |

Confirmation: ☐ No LinuxSampler / libgig / gigedit / JSampler / QSampler source code was read or copied.

## 8. Decisions made

| DECISIONS.md entry | Summary |
|---|---|
| | |

## 9. Deviations from plan and why

## 10. Known bugs / tech debt

| ID | Description | Severity | Planned fix (phase) |
|---|---|---|---|
| | | | |

## 11. Risks & open questions

## 12. Go / no-go for Phase 01

- Recommendation: ☐ Go · ☐ Go with conditions · ☐ No-go
- Conditions / what's needed from the owner:
- Owner decision (filled in by owner): ☐ Approved · ☐ Changes requested — date:
