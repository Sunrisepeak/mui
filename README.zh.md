# mui

**Agent 原生的引擎与 UI 框架，可以单独使用，也可以一起使用。**

[![CI](https://github.com/Sunrisepeak/mui/actions/workflows/ci.yml/badge.svg?branch=openmui-design)](https://github.com/Sunrisepeak/mui/actions/workflows/ci.yml)
[![C++23](https://img.shields.io/badge/C%2B%2B23-modules-informational)](https://github.com/mcpp-community/mcpp)
[![code](https://img.shields.io/badge/code-Apache--2.0-green)](LICENSE)

[English](README.md) · [指南](docs/zh/README.md) · [特性](docs/zh/features.md) · [基准](docs/zh/benchmarks/README.md) · [平台](docs/zh/platforms.md) · [设计](.agents/docs/README.md)

一个仓库里的几个项目，用于界面、动画、渲染与游戏，人和 Agent 都是一等用户。开发中，朝第一个版本（0.1）推进。

## 项目

| 项目 | 是什么 |
|---|---|
| [mlibs](modules) | 每个项目之下与领域无关的库：数学、几何、文本、GPU 接口 |
| [magent](modules/projects/magent) | Agent 内核：一份操作目录同时是命令行、MCP 与协议 |
| [mrender](modules/projects/mrender) | CPU 与 GPU 同源的渲染引擎，支持 Web |
| [hanim](modules/projects/hanim) | 用于界面、视频与游戏的动画引擎 |
| [omui](modules/projects/omui) | UI 框架：一棵语义树驱动像素、动画、无障碍、Agent 与测试 |
| [meng](modules/projects/meng) · [gongfu](modules/projects/gongfu) | 游戏引擎系统；建立在它之上的格斗游戏框架 |
| [oweb](modules/projects/oweb) | 站点框架：同一棵树给人、搜索引擎和 Agent |
| [mstudio](modules/projects/mstudio) | Meng Studio：人和 Agent 一起设计同一个工程 |

依赖只向下，取用一个项目只带上它之下的部分（[AGENTS.md](AGENTS.md) §2–3）。

## 开始

```sh
omui new hello && cd hello && omui dev                       # 一个 TypeScript 应用，边运行边设计
mstudio new film --kind film && mstudio open --dir film      # 一部影片，由人和 Agent 完成
```

## 仓库

| 目录 | 内容 |
|---|---|
| [modules](modules) | 分层的 mlibs，与各[项目](modules/projects) |
| [examples](examples) · [showcase](showcase) · [site](site) | 只用公开部分做成的东西 |
| [tools](tools) · [mcpp](mcpp) · [system](system) | 本仓库的检查、构建插件，以及拆分的方式 |
| [spec](spec) | [openmui](https://github.com/openlifa/openmui) 规范，子模块 |

用 [mcpp](https://github.com/mcpp-community/mcpp) 构建与测试，工具由 [xlings](https://github.com/openxlings/xlings) 安装。Agent 的主体与效果遵循 [openas](https://github.com/openlifa/openas)。代码 Apache-2.0，规范文本 CC BY-SA 4.0。
