# Phase 05 Report — FX sends & send-effect chains

> Template: the coding agent fills this in at the end of Phase 05 (see `development-prompt.md` §5).
> Use real numbers and real command output. Mark anything not met as ❌ with an explanation.

| Field | Value |
|---|---|
| Status | ☐ Not started · ☐ In progress · ☐ Done |
| Date completed | |
| Git tag / commit | `phase-05` / |
| Agent / author | |
| Time spent | |

## 1. Phase goal & scope

**Goal (from plan):** MIDI-controllable FX sends routed to aux outputs or internal effect chains.

**Features in scope:** F-18, F-19 (see `features.md`)

**Scope changes agreed during the phase:**

## 2. Completed tasks

| Task | Files / modules | Commits | Notes |
|---|---|---|---|
| | | | |

## 3. Features implemented

| Feature | Status | Evidence (test name, screenshot, measurement) | Notes |
|---|---|---|---|
| F-18 | ☐ ✅ / 🟡 / ❌ | | |
| F-19 | ☐ ✅ / 🟡 / ❌ | | |

## 4. Acceptance criteria

| # | Criterion | Result | Evidence |
|---|---|---|---|
| 1 | CC 91 moves reverb send level smoothly (golden test) | ☐ ✅ / ❌ | |
| 2 | Send routed to aux 2 appears on that host output | ☐ ✅ / ❌ | |
| 3 | 3-effect chain processes in order; entry at position 1 skips effect 0 | ☐ ✅ / ❌ | |
| 4 | Destroying an in-use effect returns an error | ☐ ✅ / ❌ | |
| 5 | CPU cost of sends recorded | ☐ ✅ / ❌ | |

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

## 12. Go / no-go for Phase 06

- Recommendation: ☐ Go · ☐ Go with conditions · ☐ No-go
- Conditions / what's needed from the owner:
- Owner decision (filled in by owner): ☐ Approved · ☐ Changes requested — date:
