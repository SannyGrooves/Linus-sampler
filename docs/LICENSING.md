# Licensing

Status as of **2026-12-18**, checked against public sources. This is a record for the owner, not legal advice.
The owner makes the final decisions marked **OPEN**.

## Components

| Component | Version | Licence | How it is used | Notes |
|---|---|---|---|---|
| JUCE | 8.0.15 (pinned, FetchContent) | Dual: **AGPLv3** or the commercial **JUCE licence** (Starter / Indie / Pro tiers) | Framework, statically linked | **OPEN:** choose before any binary is distributed (see below). |
| VST3 SDK | bundled with JUCE 8.0.15; validator built from `v3.8.1_build_84` in CI | **MIT** (since VST 3.8, October 2025) | Plugin format | Keep the MIT licence text in distributed packages. |
| ASIO SDK | not used yet | **GPLv3** or Steinberg proprietary licence | Optional, standalone only (`-DASIO_SDK_DIR=…`) | Not committed to the repo. Without it the standalone app uses WASAPI/DirectSound. **OPEN:** decide in Phase 9 at the latest. |
| Catch2 | v3.16.1 | BSL-1.0 | Tests only | Not shipped. |
| pluginval | v1.0.4 | GPLv3 | Validation tool in CI only | Not shipped or linked. |
| Steinberg VST3 validator | from VST3 SDK v3.8.1 | MIT | Validation tool in CI only | Not shipped. |

## JUCE licence decision (OPEN)

- **AGPLv3:** free, but the whole product's source must be available under AGPLv3 to everyone who receives it.
  Compatible with a GPLv3 ASIO SDK.
- **JUCE licence:** allows closed source; the free *Starter* tier and paid *Indie/Pro* tiers have revenue limits.
  If closed source *and* ASIO are wanted, the ASIO SDK must then be used under Steinberg's proprietary licence, not GPLv3.

Until decided: the repository is private and no binaries are distributed outside the owner's own testing.

## Clean-room statement

No LinuxSampler, libgig, gigedit, QSampler or JSampler source code, artwork or assets are used or were read
while writing this code. Behaviour is specified in `features.md` from public documentation pages.
