# Linus-sampler


OpenStream Sampler (working title) — rebuild plan.
Planning repository for a clean-room JUCE 8 sampler for Windows (VST3 plugin + standalone .exe),
based on an analysis of LinuxSampler's documented features.

| File | Purpose |
|---|---|
| [`features.md`](features.md) | Feature analysis of LinuxSampler (what each feature does, how it works, how the user uses it, sources, LSCP commands, rebuild priority), plus feature matrix and open questions |
| [`development-prompt.md`](development-prompt.md) | Self-contained prompt for a coding agent: constraints, architecture, and 10 phases (0–9) with tasks and acceptance criteria |
| [`website/`](website) | Marketing page (`website/index.html`) with GUI and menu concept images; regenerate the images from `design/ui-concepts.html` with `design/render_concepts.py` |
| [`phase-reports/`](phase-reports) | One report template per phase (`phase-00-report.md` … `phase-09-report.md`), filled in by the agent at the end of each phase |

## Sources analysed

- https://www.linuxsampler.org/screenshots.html
- https://www.linuxsampler.org/windows.html
- https://www.linuxsampler.org/jsampler/manual/html/jsampler.html
- https://www.linuxsampler.org/api/lscp-1.7.html

## How to use

1. Review `features.md`, especially §L *Open questions*, and adjust priorities.
2. Give `development-prompt.md` to the coding agent.
3. After each phase the agent fills in `phase-reports/phase-NN-report.md`, tags `phase-NN`, pushes and stops.
   Review the report and record go/no-go in its last section.

This repository contains documentation only. No LinuxSampler code, artwork or assets are included.
