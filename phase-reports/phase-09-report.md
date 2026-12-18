# Phase 09 Report — Packaging, validation & documentation

> Template: the coding agent fills this in at the end of Phase 09 (see `development-prompt.md` §5).
> Use real numbers and real command output. Mark anything not met as ❌ with an explanation.

| Field | Value |
|---|---|
| Status | ☐ Not started · ☐ In progress · ☐ Done |
| Date completed | |
| Git tag / commit | `phase-09` / |
| Agent / author | |
| Time spent | |

## 0. Phase-specific: DAW matrix

| DAW + version | Load | Play | Multi-out | Automation | Save/reopen | Notes |
|---|---|---|---|---|---|---|
| Reaper | | | | | | |
| Cubase / Nuendo | | | | | | |
| Bitwig | | | | | | |
| Ableton Live | | | | | | |
| FL Studio | | | | | | |

## 1. Phase goal & scope

**Goal (from plan):** A release candidate that installs cleanly and is documented.

**Features in scope:** F-04, F-24 (see `features.md`)

**Scope changes agreed during the phase:**

## 2. Completed tasks

| Task | Files / modules | Commits | Notes |
|---|---|---|---|
| | | | |

## 3. Features implemented

| Feature | Status | Evidence (test name, screenshot, measurement) | Notes |
|---|---|---|---|
| F-04 | ☐ ✅ / 🟡 / ❌ | | |
| F-24 | ☐ ✅ / 🟡 / ❌ | | |

## 4. Acceptance criteria

| # | Criterion | Result | Evidence |
|---|---|---|---|
| 1 | Installer installs/uninstalls cleanly on fresh Windows 10 and 11 VMs | ☐ ✅ / ❌ | |
| 2 | All validators and tests green in CI on the release tag | ☐ ✅ / ❌ | |
| 3 | DAW matrix filled in | ☐ ✅ / ❌ | |
| 4 | User manual covers every Must and Should feature | ☐ ✅ / ❌ | |
| 5 | KI-1, KI-2, KI-3 each have a named passing test | ☐ ✅ / ❌ | |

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

## 12. Go / no-go for release

- Recommendation: ☐ Go · ☐ Go with conditions · ☐ No-go
- Conditions / what's needed from the owner:
- Owner decision (filled in by owner): ☐ Approved · ☐ Changes requested — date:
