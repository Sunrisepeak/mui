# mui

**Agent-native engines and a UI framework, made to be used one by one or together.**

[![CI](https://github.com/Sunrisepeak/mui/actions/workflows/ci.yml/badge.svg?branch=openmui-design)](https://github.com/Sunrisepeak/mui/actions/workflows/ci.yml)
[![C++23](https://img.shields.io/badge/C%2B%2B23-modules-informational)](https://github.com/mcpp-community/mcpp)
[![code](https://img.shields.io/badge/code-Apache--2.0-green)](LICENSE)

[中文](README.zh.md) · [Guide](docs/en/README.md) · [Features](docs/en/features.md) · [Benchmarks](docs/en/benchmarks/README.md) · [Platforms](docs/en/platforms.md) · [Design](.agents/docs/README.md)

Several projects in one repository, for interfaces, animation, rendering and games, in which people and agents are both first-class users. In development, heading for a first release (0.1).

## Projects

| Project | What it is |
|---|---|
| [mlibs](modules) | Domain-free libraries beneath every project: mathematics, geometry, text, the GPU interface |
| [magent](modules/projects/magent) | The agent kernel: one operation catalog as a command line, MCP and a protocol |
| [mrender](modules/projects/mrender) | A renderer whose CPU and GPU paths share one source, the Web among its targets |
| [hanim](modules/projects/hanim) | An animation engine for interfaces, video and games |
| [omui](modules/projects/omui) | A UI framework: one semantic tree drives pixels, motion, accessibility, agents and tests |
| [meng](modules/projects/meng) · [gongfu](modules/projects/gongfu) | A game engine system; a fighting-game framework on it |
| [oweb](modules/projects/oweb) | A site framework: one tree for people, search engines and agents |
| [mstudio](modules/projects/mstudio) | Meng Studio: people and agents design one project together |

The layers point down only, so taking one project takes what is beneath it ([AGENTS.md](AGENTS.md) §2–3).

## Start

```sh
omui new hello && cd hello && omui dev                       # an application in TypeScript, designed live
mstudio new film --kind film && mstudio open --dir film      # a film, by people and agents
```

## Repository

| Directory | What it holds |
|---|---|
| [modules](modules) | mlibs in layers, and the [projects](modules/projects) |
| [examples](examples) · [showcase](showcase) · [site](site) | What is made with them, from their public parts alone |
| [tools](tools) · [mcpp](mcpp) · [system](system) | The repository's checks, build plugins, and how it is split |
| [spec](spec) | The [openmui](https://github.com/openlifa/openmui) specification, a submodule |

Built and tested with [mcpp](https://github.com/mcpp-community/mcpp); tools are installed by [xlings](https://github.com/openxlings/xlings). Agents' actors and effects follow [openas](https://github.com/openlifa/openas). Code Apache-2.0; specification CC BY-SA 4.0.
