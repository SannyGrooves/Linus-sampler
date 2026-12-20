# Phase 09 Report — Packaging, validation & documentation

| Field | Value |
|---|---|
| Status | ☐ Not started · ☑ In progress · ☐ Done |
| Date completed | 2026-12-20 |
| Git tag / commit | `phase-09` (tag to be created by the owner) / `71707b8` |
| Agent / author | Claude (Anthropic) for SannyGrooves |
| Time spent | Phases 1–8 were built in one continuous session at the owner's request ("write complete app") |

## 1. Phase goal & scope

**Goal (from plan):** A release candidate that installs cleanly and is documented.

**Features in scope:** F-04, F-24 (see `features.md`)

**Scope changes agreed during the phase:** The owner asked for the complete application in one go, so phases were not stopped
for review between them, and no per-phase tags were pushed (the git proxy rejects tag pushes; see Phase 0).

## 2. Completed tasks

| Task | Files / modules | Commits | Notes |
| --- | --- | --- | --- |
| User manual, LSCP reference, testing guide | docs/USER_MANUAL.md, LSCP.md, TESTING.md | 71707b8 |  |
| README with screenshots | README.md | 71707b8 |  |
| CI artifacts (VST3 + .exe) for Release and Debug | .github/workflows/build.yml | 71707b8 |  |

## 3. Features implemented

| Feature | Status | Evidence (test name, screenshot, measurement) | Notes |
| --- | --- | --- | --- |
| F-04 | 🟡 | VST3 + standalone built in CI; installer not written yet |  |
| F-24 | ✅ | docs/USER_MANUAL.md |  |

## 4. Acceptance criteria

| # | Criterion | Result | Evidence |
| --- | --- | --- | --- |
| 1 | Installer installs/uninstalls cleanly on fresh Windows 10 and 11 VMs | ❌ not done | no Inno Setup script yet; needs the licence decision and Windows VMs |
| 2 | All validators and tests green in CI on the release tag | ⏳ | tag to be created by the owner |
| 3 | DAW matrix filled in | ❌ | needs the owner's Windows DAWs |
| 4 | User manual covers every Must and Should feature | ✅ | docs/USER_MANUAL.md |
| 5 | KI-1, KI-2, KI-3 each have a named passing test | 🟡 | KI-1: `The audio thread never allocates...`, `Adding and removing channels...`; KI-2: `A slow disk makes voices fade out...`, `Voice limit is honoured...`; KI-3 (commands must not block on file I/O): `Background loading: progress, completion...` keeps issuing commands while a load runs; there is no instrument editor, so the original gigedit scenario doesn't apply |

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

See Phases 01–06.

## 7. Sources used (clean-room record)

| Document / spec | URL | Used for |
| --- | --- | --- |
| features.md (own analysis of LinuxSampler documentation) | repo | feature behaviour |
| LSCP 1.7 specification | https://www.linuxsampler.org/api/lscp-1.7.html | command semantics, result codes |


Confirmation: ☑ No LinuxSampler / libgig / gigedit / JSampler / QSampler source code was read or copied.

## 8. Decisions made

| DECISIONS.md entry | Summary |
| --- | --- |
| D-017 | Optional LTO |

## 9. Deviations from plan and why

Phase 9 is only partly done: packaging and sign-off need the owner.

## 10. Known bugs / tech debt

| ID | Description | Severity | Planned fix (phase) |
| --- | --- | --- | --- |
| P9-1 | No installer | High | Phase 9 |
| P9-2 | Licence (AGPLv3 vs commercial JUCE) undecided | High | owner |
| P9-3 | ASIO not enabled | Medium | owner, after licence check |

## 11. Risks & open questions

Release depends on: licence decision, DAW matrix on Windows, installer.

## 12. Go / no-go for release

- Recommendation: ☐ Go · ☑ Go with conditions · ☐ No-go — conditions: licence decision, DAW matrix, installer
- Owner decision (filled in by owner): ☐ Approved · ☐ Changes requested — date:
