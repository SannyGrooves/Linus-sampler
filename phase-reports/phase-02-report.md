# Phase 02 Report — Instrument formats & background loading

> Template: the coding agent fills this in at the end of Phase 02 (see `development-prompt.md` §5).
> Use real numbers and real command output. Mark anything not met as ❌ with an explanation.

| Field | Value |
|---|---|
| Status | ☐ Not started · ☐ In progress · ☐ Done |
| Date completed | |
| Git tag / commit | `phase-02` / |
| Agent / author | |
| Time spent | |

## 0. Phase-specific: GIG gate (clean-room)

| Planned GIG documentation source | Licence / provenance | Approved? (owner) |
|---|---|---|
| | | ☐ |

GIG outcome: ☐ implemented (sub-phase 2c) · ☐ deferred, reason:

SFZ opcode subset and SF2 generator/modulator subset implemented: link to `docs/DECISIONS.md` entries.

## 1. Phase goal & scope

**Goal (from plan):** Load SFZ, then SF2, then (gated) GIG instruments in the background with progress.

**Features in scope:** F-06, F-09, F-13, F-29 (see `features.md`)

**Scope changes agreed during the phase:**

## 2. Completed tasks

| Task | Files / modules | Commits | Notes |
|---|---|---|---|
| | | | |

## 3. Features implemented

| Feature | Status | Evidence (test name, screenshot, measurement) | Notes |
|---|---|---|---|
| F-06 | ☐ ✅ / 🟡 / ❌ | | |
| F-09 | ☐ ✅ / 🟡 / ❌ | | |
| F-13 | ☐ ✅ / 🟡 / ❌ | | |
| F-29 | ☐ ✅ / 🟡 / ❌ | | |

## 4. Acceptance criteria

| # | Criterion | Result | Evidence |
|---|---|---|---|
| 1 | SFZ and SF2 fixtures load and render correctly (golden tests) | ☐ ✅ / ❌ | |
| 2 | Multi-instrument files list all instruments; index N loads instrument N | ☐ ✅ / ❌ | |
| 3 | Loading while another channel plays causes no glitch (KI-1) | ☐ ✅ / ❌ | |
| 4 | Corrupt/unsupported file → error, no crash, no partial state | ☐ ✅ / ❌ | |
| 5 | Non-ASCII paths load | ☐ ✅ / ❌ | |
| 6 | GIG implemented with approved sources, or explicitly deferred | ☐ ✅ / ❌ | |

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

## 12. Go / no-go for Phase 03

- Recommendation: ☐ Go · ☐ Go with conditions · ☐ No-go
- Conditions / what's needed from the owner:
- Owner decision (filled in by owner): ☐ Approved · ☐ Changes requested — date:
