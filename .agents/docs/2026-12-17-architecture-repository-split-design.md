# 项目架构与仓库拆分的综合方案

状态：草案，待 review（2026-12-17）。基线：`6fb0adb0`（PR #1）。决策：D-291–D-304（提议）。上级：[0.1.0 顶层方案](2026-11-26-release-0.1.0-top-level-design.md)、[omui 与 meng 的顶层设计](2026-11-18-omui-meng-top-level-design.md)。本文取代后者 §3 的“先达标再拆、三层三个仓库”（D-232）与 0.1.0 方案的第 11 条门的写法，沿用它的三层依赖规则（D-231）。并入：[工具链的四层](2026-11-26-toolchain-four-layers-design.md)（RL7）是本文 §5.1 的前置。

## 0. 核心点（review 入口）

1. **一个组织、十二个代码仓库。** 项目拆到 `meng-engine` 组织下，每个品牌一个仓库；hanim 在 `Sunrisepeak/hanim`；mui 留下历史、内部资料与整个系统的入口（§4）。
2. **omui 是 meng 的 UI 框架**，可以单独使用。对外的层级是 meng ⊃ { mlibs、mpal、mrender、hanim、omui、oweb、ldesign、gongfu }。
3. **Live Design 分三部分**：内核在 mlibs（与领域无关），各领域的适配器留在各领域（UI 的在 omui），**产品**（开发宿主、跨领域的工作区、回放的编辑与导出）独立成仓库，暂名 `ldesign`（§3.3）。
4. **依赖只按 git 的提交**，不发布到 mcpp-index。每个仓库的根清单有一张表钉住下层仓库的提交；整个系统的一组提交记在一个数据文件里（版本列车，§6）。
5. **先在 mui 里收敛，再一天切完。** 切换之前 mui 是唯一的事实来源；每个目标仓库的导出物在 mui 的 CI 里各自从零构建并测试，全绿才切（§7、§8）。
6. **真正的工作量在横切系统**：`tools/devtools`（27,509 行，一个包）、系统基准、文档、CI 与 901 条跨仓库的路径依赖；各项目自己的代码几乎不用动（§5）。
7. **每个仓库同一个形状**：单 PR、README 不超过 100 行、自己的 `AGENTS.md`、STATUS 与车道（§4.3）。

## 1. 事实（2026-12-17，从清单与目录读出）

- 工作区 177 个成员；`.cpp` 与 `.cppm` 共 385,536 行；PR #1 改动 3,534 个文件。`meng-engine` 组织建于 2026-11-26，没有仓库。
- 项目一级的依赖没有环，方向全部向下。跨项目的边（含测试、构建、feature 与平台块里的）共 901 条，全是 `path` 依赖。
- 各部分的规模：

| 部分 | 成员 | 行 | 对下的依赖（边数） |
|---|---|---|---|
| mlibs（`modules/base`、`gfx`、`content`，不含 mpal） | 38 | 5.4 万 | 第三方 |
| mpal | 1 | — | 只有 `mcpplibs.os` |
| mrender | 20 | 3.8 万 | mlibs 75 |
| hanim | 9 | 3.1 万 | mlibs 41、mrender 5 |
| omui（含 `mcpp/` 的构建插件与 12 个示例） | 48 | 13.0 万 | mlibs 106、mrender 45、hanim 14、规范 8 |
| oweb | 4 | 0.5 万 | omui 13、mlibs 16 |
| meng | 23 | 4.5 万 | mlibs 91、mrender 10、hanim 4、omui 2（都在桥 `meng.ui`） |
| gongfu | 5 | 1.6 万 | mlibs 5、mrender 3、hanim 1；不依赖 meng 与 omui |
| xtools | 3 | 0.3 万 | omui 12、meng 6、hanim 4、mlibs 7、mrender 2、gongfu 1 |
| 作品（`showcase`） | 15 | 3.0 万 | 13 个成员依赖 meng；只有 `markdown_wall` 与 `style_gallery` 只依赖 omui |
| `tests/`（基准、对手、体积、插件样例） | 8 | 0.6 万 | `omui.bench` 依赖 5 个作品与七个项目 |
| `tools/devtools` | 1 | 2.8 万 | 清单上只依赖 mlibs 与 mpal；功能上认识每一层 |
| 官网（`site`） | 1 | 0.1 万 | omui 6、mlibs 2、meng 1（视频工具，构建时） |

- 拆分已有的基础：七个项目的身份（`*.project.xdef.json`）带 `tier`；lint `project-dag`；CI 的 `split` 车道按三层导出并各自测试，第二轮矩阵三行全绿（run 45980610489）。
- mcpp 的能力（2026.11.27.1；本仓库尚未用过，2026-12-17 在一个临时的两仓库工程里试过下面三条）：git 依赖写 `tag`、`branch` 或 `rev`，键选择仓库里的哪一个包（没有子目录参数）。试过的：① 根的 `[workspace.dependencies]` 写 `git` 加 `rev`，成员写 `x.workspace = true`，构建通过；② 同一个仓库的两个包钉在两个提交上，根的声明胜出并给出警告；③ 根表里 `path` 加 `override = true` 替换一个由 git 依赖请求的包，本地未提交的改动生效。
- `Sunrisepeak/Hanim` 已存在：2024 年的代码（xmake），与现在的 hanim 无共同历史。
- 工具链落后于最新发布：mcpp 2026.11.27.1（最新 2026.12.13.2）、mtest 0.11.3（0.11.6）、mcpplibs.os 0.4.8（0.4.13）、cmdline 0.0.3（0.6.0）。
- 钉住的 mcpp 2026.11.27.1 在 2026-12-17 已不能构建 `meng.video` 与 `meng.video.webm`：一个第三方包对 `mcpplibs.os` 的范围请求（`^0.4.7`）随索引解析到 0.4.14，它带来的 openkal 0.27.1 要求 mcpp ≥ 2026.12.13.1。`mcpp.lock` 不提交，所以传递依赖里的范围会随索引浮动。

## 2. 已定的前提（2026-12-17）

| # | 前提 |
|---|---|
| 1 | omui 是 meng 游戏引擎的 UI 框架 |
| 2 | mrender、mpal、oweb、gongfu 各自一个仓库，在 `meng-engine` 下；作品合成一个仓库 |
| 3 | hanim 在 `Sunrisepeak/hanim`；包名带 `sunrisepeak`，模块名以 `hanim` 开头 |
| 4 | 不发布到 mcpp-index；依赖按 mcpp 的 git 加分支或提交 |
| 5 | 历史留在 mui；新仓库与它们的 PR 不带原来的提交历史 |
| 6 | 内部资料（设计、决策、STATUS）先留在 mui |
| 7 | 每个仓库尽量单 PR；每个仓库的 README 简洁，100 行以内 |
| 8 | 先在 mui 里收敛，导出演练全绿后一次切完 |

## 3. 项目架构

### 3.1 层与依赖规则

三层只许向下（D-231）不变；仓库是对层的细分，仓库之间同样无环，测试依赖也算。

```
层 0  mpal   mlibs                      通用库、纯接口、Agent 内核、工具内核
层 1  mrender                           渲染
层 2  hanim                             动画
层 3  omui   gongfu                     UI 框架；格斗框架（只用到层 0–2）
层 4  oweb   ldesign   meng             站点框架；Live Design 的产品；引擎与工具链总入口
层 5  showcase   site                   作品与系统基准；官网与文档
元    mui                               历史、内部资料、版本列车、多仓库工作区、系统级的门
```

基础层 = 层 0–2，框架层 = omui、oweb、ldesign，引擎层 = meng、gongfu、作品。lint `project-dag` 改为按仓库表检查（§8 的 SP1）。

### 3.2 每个项目的核心与功能点

| 项目 | 核心（一句话） | 功能点（现有的包） | 标注 |
|---|---|---|---|
| mlibs | 与领域无关的通用库、纯抽象接口与通用工具链 | Agent 内核与工具内核（`agent`、`control`、`control.gen`、`cts`）；声明数据（`json`、`xdef`、`ts`）；`math`、`geom`、`memory`、`utils`；文字栈（`text` 及字体与裁剪、`unicode`、`layout`、`markdown`、`i18n`）；`rhi`（纯接口）与 `shader`；`simulation`、`dynamics`、`pipeline`；工具库（`build`、`compose`、`delivery`、`project`）；`image` | 稳定与预览 |
| mpal | 按用途划分的系统服务，每个平台一份 | 通知、选择、传输、启动、偏好、D-Bus | 预览 |
| mrender | CPU 与 GPU 同源、Web 优先、像素可供 Agent 审查的渲染引擎 | 显示列表与 CPU 参考光栅（`raster`、`display`）；渲染图（`graph`、`frame`）；`vector`、`effect`、`mesh`、`particle`、`text`；终端的字符格（`cells`）；后端 `rhi.sdl`、`rhi.webgl`、`rhi.webgpu`；`scene`、`asset`；CTS；`tool` | 稳定与预览 |
| hanim | 可组合、Agent 原生的动画引擎，一套能力支撑 UI 动画、视频与游戏动画 | 取值、曲线与通道（`core`）；时间线与导演（`timeline`、`timeline.tool`）；`skeleton` 与它的 CTS；表示（`visual`、`rhi`）；`studio`；伞包 | 稳定 |
| omui | 一棵语义树同时驱动像素、强动画、无障碍、Agent 与测试；meng 的 UI 框架 | 语义树、内核与视图（`semantic`、`core`、`view`、`viewdoc`、`expr`）；组件（`ui.base`、`ui.canvas`、`ui.markdown`、`ui.timeline`）；`theme`；脚本（`lang`、`lang.js`、`lang.ts`）；宿主（`host.sdl3`、`host.sdl3.gpu`、`host.web`、`host.terminal`、`host.headless`、`host.android`）；`accessibility` 与桥；`agent`、`mcp`；设计适配器 `designer`；`gen`、构建插件 `omui.build`、`cli`、`entry.player`、`entry.launcher`、`player`、`sdk`；`abi`、`native`、`reflect`；CTS；示例与模板 | 稳定与预览 |
| oweb | 一棵语义树发布成站点，人、搜索引擎与 Agent 各按自己的方式读 | 路由与内容管线（`oweb`）；`reader`；`rules`；`shell`（搜索与外壳）；三个预设 | 预览 |
| ldesign（暂名） | Live Design 的产品：应用即设计器，人与多个 Agent 在同一份设计上工作，过程可以回放成作品 | 见 §3.3 | 预览 |
| meng | 人和 Agent 地位对等地开发与游玩的 Agent 原生游戏引擎系统 | 内核：`matter`（规律与实验室）、`cellular`、`dynamics`、`field`、`particles`、`nav`、`audio`、`video`、`input`；游戏层：`world`、`runtime`、`playtest`、桥 `meng.ui`；工具链总入口（`xtools`、检查器、试听） | 预览与实验 |
| gongfu | 确定性、可回滚、角色即数据的格斗游戏框架 | `rules`、`data`、`present2d`、`studio`、伞包 | 实验 |
| 作品 | 验证线：每个作品是真实可用的东西 | Quay（3D）、Kiln（2D）、Glade、Swarm、格斗、砖块、Markdown 墙、风格画廊、宣传片；系统基准与对手并排 | 各自的标注 |
| 官网 | 一个页面的演出加最小文档集 | `site`；`docs/` 的站点 | 预览 |

横切的契约不随拆分改变：六个 Agent 原语与八个原生性质（CTS 在契约 owner 处）、xdef 的声明数据、能力只有一个 owner、CPU 是 GPU 的参考、`std::expected` 的错误、每个公开 API 的 L0–L4。

### 3.3 Live Design 的三部分与它的仓库

| 部分 | 是什么 | 现在在哪里 | 去向 |
|---|---|---|---|
| 内核 | 历史（提交、分支、标签）、源的契约（`mlibs.agent.sources@1`）、工作区、认领、回放的格式（`replay@1`） | `mlibs.agent`（5,790 行，被 40 多个包使用） | 留在 mlibs |
| 适配器 | 一个领域的源怎么被编辑与求值：UI 的 `design.*` 动词、预览与变体、演出的测量（`design.show`） | `omui.designer`（3,083 行），目录在 `omui.agent` | 留在 omui |
| 呈现 | 导演、回放的播放 | `hanim.timeline`、`omui.sdk` 的 Replayer | 留在各自的 owner |
| 产品 | 开发宿主、跨领域的工作区与画布、多 Agent 的标识与认领的界面、历史的浏览、回放的编辑与导出、Live Design 的评测任务 | `omui.entry.devhost`（354 行）、xtools 里把几个领域的源放进一个工作区的部分、devtools 的 `eval` 里属于 Live Design 的任务；其余（D-151、D-160 的界面）尚未实现 | **新仓库 `ldesign`** |

- **适配器不能搬出 omui**：`omui.entry.player`（`design` feature）与 `omui.lang.js` 依赖 `omui.designer`，而它依赖 omui 的十个包；搬出去两个仓库就成环。release 仍在构建期去掉它（D-149）。
- **ldesign 在层 4**：依赖 mlibs、hanim、omui；别的领域的适配器（动画的 `hanim.studio`、格斗的 `gongfu.studio`、引擎的）经贡献清单发现，不编入，所以它不依赖 meng 与 gongfu。
- **切换那天它的内容不多**（开发宿主、工作区的组合、评测任务、指南与模板）；它的意义是给 D-149、D-151、D-160 的产品一个门面与归属。界面一律用 omui 自举。
- 名字未定（§11）：`ldesign`、`ldesigner`、`livedesign`；本文暂用 `ldesign`，包 `ldesign.*`，命令 `ldesign`。

## 4. 仓库拆分

### 4.1 仓库表

| 仓库 | 来自 mui 的路径 | 包 | 依赖的仓库 |
|---|---|---|---|
| `meng-engine/mlibs` | `modules/base`（除 `mpal`）、`modules/gfx`、`modules/content`；devtools 的通用部分 | 38 + 工具包 | — |
| `meng-engine/mpal` | `modules/base/mpal` | `mcpplibs.mpal` | — |
| `meng-engine/mrender` | `modules/projects/mrender` | 20 | mlibs |
| `Sunrisepeak/hanim` | `modules/projects/hanim` | 9（`sunrisepeak.hanim`、`sunrisepeak.hanim.*`） | mlibs、mrender |
| `meng-engine/omui` | `modules/projects/omui`（除 `entry/devhost`）、`mcpp/`、`examples/`、`tests/size`、`tests/plugins`、omui 的文档 | 约 50 | mlibs、mpal、mrender、hanim、规范 |
| `meng-engine/gongfu` | `modules/projects/gongfu` | 5 | mlibs、mrender、hanim |
| `meng-engine/oweb` | `modules/projects/oweb` | 4 | mlibs、omui |
| `meng-engine/ldesign` | `omui/entry/devhost`、xtools 的工作区组合、Live Design 的评测 | 少量 | mlibs、hanim、omui |
| `meng-engine/meng` | `modules/projects/meng`、`modules/projects/xtools` | 26 | mlibs、mrender、hanim、omui |
| `meng-engine/showcase` | `showcase/`、`tests/bench`、对手 | 约 20 | 以上全部 |
| `meng-engine/site` | `site/`、`docs/` 的站点 | 1 | omui、oweb、meng |
| `meng-engine/.github` | 组织主页、共用的工作流 | — | — |
| `Sunrisepeak/mui`（元） | `.agents/docs`、`AGENTS.md`、版本列车、多仓库工作区、系统级的门 | — | 全部（只在工作区里） |

规范仍在 `openlifa`（openmui、openas）；`mwrap`、`os`、`cmdline`、`mtest` 仍在 `mcpplibs`；`spec/` 子模块改成对 `openlifa/openmui` 的 tag 的 git 依赖。

### 4.2 包名、模块名与地址

- 包名是品牌名，与组织无关：`mlibs.*`、`mrender.*`、`omui.*`、`oweb.*`、`meng.*`、`gongfu.*`、`xtools.*` 不改。
- hanim 的九个包统一成 `sunrisepeak.hanim` 与 `sunrisepeak.hanim.<名>`，模块名仍是 `hanim`、`hanim.<名>`（清单的 `primary-module` 写明，现在的伞包已是这样）。“包的身份就是主要模块名”这条规则对它是写明的例外。
- mpal 的包名保持 `mcpplibs.mpal`。
- 清单里的 `repo`、文档里的地址（170 个文件提到 `Sunrisepeak/mui`）、官网的 Pages 地址（现在是 `sunrisepeak.github.io/mui/`，站点的基路径与预算检查依赖它）在导出时改写。

### 4.3 每个仓库的形状

```
<仓库>/
  README.md            ≤ 100 行
  AGENTS.md            本仓库的规则，≤ 60 行；系统的规则引用 mui 的 AGENTS.md
  STATUS.md            本仓库的任务与红灯，≤ 200 行
  mcpp.toml            [workspace]、工具环境、[workspace.dependencies]（下层仓库的提交）
  <成员目录>/           路径就是包名（lint layout 不变）
  docs/                本项目的用户文档
  tests/               只属于本仓库的系统测试
  .github/             车道数据（ci.lanes.xdef.json）与对共用工作流的引用
  repo.xdef.json       本仓库的身份：层、依赖的仓库、项目
```

**README（≤ 100 行，lint `readme`）** 的次序与各段的上限：

| 段 | 内容 | 行 |
|---|---|---|
| 标题与一句话 | 项目身份里的那一句，与 `*.project.xdef.json` 逐字相同 | 3 |
| 一张图或一段演示 | 无头生成，小于 1 MB | 3 |
| 标志性特性 | 三到五条，每条一行，带证据的指针 | 8 |
| 开始 | 依赖的写法与最小的一段代码（是 CI 运行的文件的一个区域） | 20 |
| Agent 面 | 端点、目录、`describe` | 8 |
| 包 | 一张表，每个包一行；多于 15 个的指向 `docs/` | 25 |
| 状态 | 标注、平台、已知的局限 | 8 |
| 在系统里的位置 | 它依赖谁、谁用它；指向 meng 与 mui | 6 |
| 许可 | 一行 | 2 |

没有徽章堆、没有更新日志、没有设计过程；这些在 `docs/` 与 mui。

**单 PR**：`main` 上只有一个种子提交（许可与一行 README）。导出物是分支 `design` 的第一个提交，开成该仓库的 PR #1；之后的工作都是这个 PR 上的检查点，节点处合入 `main`。下层的提交被上层钉住，所以 PR 分支不改写历史（不 rebase、不强推）。

**CI**：每个仓库推送只跑 lint；车道按提交信息的 `CI:` 选（D-254 不变）；另有一个夜间作业用下层仓库各自分支的最新提交构建，提前发现断裂。hanim 在个人账号下，组织的密钥与机器人到不了它，它的合并与列车升级单独做。

### 4.4 mui 留下什么

- **历史**：切换前的最后一棵完整的树打 tag `pre-split`。
- **内部资料**：`.agents/docs`（设计、D-1 起的决策、STATUS 与归档）与 `AGENTS.md`（整个系统的规则）。代码注释里的 D 编号继续指向这里。
- **系统的入口**：版本列车 `train.xdef.json`、仓库表 `repos.xdef.json`、多仓库工作区（各仓库并排检出，根清单把跨仓库的包指回本地路径）、系统级的门（平台表、声明台账、发布门的对账）。
- 切换之后 mui 的树里不再有代码：同一份代码只有一个地方。

## 5. 横切系统的归属

### 5.1 `tools/devtools`（27,509 行）

| 部分 | 行 | 去向 |
|---|---|---|
| lint（规则内核与通用规则） | 3,438 | mlibs 的工具包；层级表、项目表、允许清单改成各仓库的数据 |
| `govern`、`ci` 与车道、`api`、`docs` | 1,810 | mlibs 的工具包 |
| 浏览器、CDP、AT-SPI 的驱动 | 2,536 | omui |
| `check`（站点、接管、滚动、分发、无障碍、Android、Pages） | 4,690 | omui 为主；站点的随 site |
| `bench`（应用、站点、窗口、Material 3） | 3,850 | 应用的随 omui；窗口与系统基准随 showcase |
| `eval`（冷启动、任务、热重载、动画、对局） | 2,518 | Live Design 的随 ldesign；对局随 gongfu |
| `closure`、`consumer` | 1,952 | 检查的内核进 mlibs，各项目的条目是数据 |
| `release`、台账、平台表 | 1,419 | mui |
| 其余（媒体、改名、对比、GPU） | 1,135 | 随各自的 owner |

每个仓库经 git 依赖取 mlibs 的工具包（`tools = [...]`），自己的检查是自己仓库里的一个主体。这是 RL7 的 T0–T2；RL7 的 review 与 RL8 成为切换的前置。

### 5.2 其余

| 现在 | 去向 |
|---|---|
| `mcpp/`（`omui.build`） | omui |
| `examples/`（12 个，指南的代码块引用它们） | omui |
| `tests/bench`、对手 | showcase |
| `tests/size`、`tests/plugins` | omui |
| `docs/`（指南、参考） | 各项目的随项目；站点把它们组合起来 |
| `docs/release.platforms.xdef.json`、`release.claims.xdef.json` | mui |
| `.clang-format`、lint 的通用配置 | mlibs 的工具包写出并检查各仓库的副本 |
| 像素基线、README 的图片 | 随产生它们的测试 |

## 6. 依赖机制

1. **一张根表。** 每个仓库的根清单用 `[workspace.dependencies]` 列出它用到的每个外部包，写 `git` 与 `rev`；成员只写 `x.workspace = true`。跨仓库的边因此只在一个文件里出现。
2. **用 `rev`。** 提交固定，不需要提交 `mcpp.lock`；分支只在夜间作业里用。
3. **根钉住整张图。** 键是按包的，所以根表列出传递用到的每一个下层包（omui 约 70 行，meng 与 showcase 约 150 行），由工具生成，不手写。
4. **版本列车。** mui 的 `train.xdef.json` 记每个仓库的一个提交；`sync` 按它写各仓库的根表。一次升级自下而上：下层的提交进列车，上层各一个改根表的提交。
5. **本地同时改几层。** mui 的多仓库工作区把仓库并排检出，生成的根清单用 `path` 加 `override = true` 把跨仓库的包指回本地；一次跨层的改动是几个仓库里同名的分支加一次列车升级。
6. **范围请求由根钉住。** 传递依赖里的范围随索引浮动（§1 的事实），一组提交因此不足以复现一次构建。根表对被范围请求的包（`mcpplibs.os` 一类）写确切版本加 `override = true`，列车同时记这些版本；`mcpp.lock` 是否改为提交见 §11。
7. **第三方的其余不变**：mwrap、os、cmdline、mtest、nlohmann.json 等仍按版本取；mwrap 迁到合集包是另一个检查点（合集目前不声明 Web 与 Android，`harfbuzz` 固定带 FreeType，先向上游补）。

## 7. 切换

1. 条件：§8 的 SP0–SP8 完成；每个目标仓库的导出物在 mui 的 CI 里从零构建并通过它的全部测试；系统级的预检用导出物通过。
2. 自下而上推送：mlibs、mpal → mrender → hanim → omui、gongfu → oweb、ldesign、meng → showcase、site。每个仓库：种子提交，分支 `design` 上导出物的一个提交，开 PR #1，把它的提交写进列车，跑它的 CI，再推上一层。
3. `Sunrisepeak/Hanim`：原来的树打 tag `legacy-2024`，新的树作为一个 PR 替换它。
4. mui：打 tag `pre-split`，删去代码，留下 §4.4 的三样。PR #1 在此之前合入 `main`。
5. 之后 0.1.0 方案剩下的任务在各自的仓库里做；发布门由 mui 的工作区按列车对账，第 11 条门改为“每个仓库的导出物各自从零构建并通过全部测试，导出物里没有内部资料”。

## 8. 收敛任务（切换之前，在 mui 里）

| 任务 | 内容 | 验证 |
|---|---|---|
| SP0 | 工作区里未提交的改动进 PR；工具链升到最新（mcpp 已在 2026-12-17 升到 2026.12.13.2；mtest、os、cmdline 待升），`mcpp clean --stale`，本机全量预检 | 预检全部成员通过 |
| SP1 | 仓库表 `repos.xdef.json`（仓库 → 路径、层、依赖的仓库）；lint `project-dag` 按它检查仓库之间无环 | lint 0；表覆盖每个成员与每个顶层目录 |
| SP2 | 切四条边：`meng.runtime` 的测试对 gongfu 的依赖；xtools 对 `gongfu.studio` 与 `hanim.studio` 的硬依赖改为贡献清单；`tests/bench` 与作品归到层 5；devhost 与工作区的组合归到 ldesign。hanim 的包改名 | lint 0；所属成员的测试 |
| SP3 | 901 条跨仓库的边收到根表（先仍写 `path`），成员写 `x.workspace = true` | 全量构建与原来逐位相同的测试结果 |
| SP4 | devtools 按 §5.1 分开（RL7、RL8） | `lint --self-test`；每个部分只依赖它那一层 |
| SP5 | 目录归位：`mcpp/`、`examples/`、`tests/`、`docs/` 按 §5.2；`spec/` 改 git 依赖 | 全量预检 |
| SP6 | 每个仓库的 README（lint `readme`）、`AGENTS.md`、STATUS、车道数据、`repo.xdef.json` | lint 0 |
| SP7 | 导出：`split` 按仓库表导出，改写根表与地址，检查没有内部资料；CI 的 `split` 车道一个仓库一行 | 每行从零构建并通过测试 |
| SP8 | ldesign 立项：身份、README、Agent 面、与适配器的边界 | 它的导出物构建并通过测试 |
| SP9 | 切换（§7） | 每个新仓库的 CI；mui 的工作区按列车通过系统级预检 |

次序：SP0 → SP1 → SP2、SP3（可并行）→ SP4 → SP5、SP6 → SP7、SP8 → SP9。SP4 最大。0.1.0 方案里跨层的在制任务（UI5、UI7、CF5）在 SP9 之前收口，免得带着跨仓库的改动切换。

## 9. 风险

| 风险 | 说明 | 做法 |
|---|---|---|
| 跨层改动变贵 | 一次同时改三层的提交变成几个 PR 加一次列车升级；“跨层接口改动数”从未统计 | SP1 起每个节点统计；多仓库工作区；夜间对下层最新提交的作业 |
| 仓库多，每个都要 lint、CI、文档 | 十二个仓库 | 通用工具包与共用工作流；每个仓库同一个形状 |
| hanim 在链条中间、在个人账号下 | 组织的自动化到不了 | 列车升级里它是手工的一步 |
| ldesign 起步时内容少 | 产品的界面多数未实现 | README 写明现状与它的边界；不为充实它而搬适配器 |
| PR 分支被改写 | 上层钉住的提交消失 | 不 rebase、不强推；lint 检查列车里的提交可达 |
| 上层的 CI 从源码构建下层 | 与现在的全量构建相当，没有变快 | 沿用 mcpp 的全局构建缓存 |
| Pages 地址变化 | 站点的基路径与预算 | 导出时改写，站点的检查在新地址上重跑 |

## 10. 做法的次序（D-185）

- ① 从本体系出发：仓库图是数据（仓库表），导出是树与表的确定函数，在切换之前每一轮 CI 都执行，所以切换是一个已经验证过的状态，不是一次事件；整个系统是一组提交（列车），是一个可以复制与比较的值。
- ② 组合已有的能力：mcpp 的按键选包的 git 依赖、工作区继承与根的覆盖；已有的 `split` 车道与项目身份。
- ③ 业界的做法：单仓库加子树导出（只读镜像），多仓库加清单工具。本方案取多仓库为事实来源，因为各品牌要各自成立；清单工具由列车与生成的根表代替。

## 11. 未定的

1. ldesign 的名字；它是否在切换那天就立仓库，还是等跨领域的工作区实现之后。
2. 切换之后 mui 的树是否删去代码（本文提议删，tag 留底）。
3. 单 PR 的含义按 §4.3 理解（一个长期的 PR，检查点是提交）；若指“导入只用一个 PR、之后按功能开 PR”，§4.3 的最后一段要改。
4. 作品是否都在一个仓库：`markdown_wall` 与 `style_gallery` 只依赖 omui，可以随 omui。
5. 工具链总入口的名字（RL7 留下的）与 xtools 是否并入 ldesign。
6. `meng-engine/site` 的 Pages 地址与域名。
7. `mcpp.lock` 是否提交（现在不提交）：提交则每个仓库的构建逐包可复现，代价是每次列车升级多一个文件的改动；本文提议先用根表的确切版本与覆盖。

## 12. 决策（提议）

| # | 决策 |
|---|---|
| D-291 | 项目拆到 `meng-engine` 组织下，每个品牌一个仓库；omui 是 meng 的 UI 框架 |
| D-292 | hanim 在 `Sunrisepeak/hanim`；包 `sunrisepeak.hanim.*`，模块 `hanim.*` |
| D-293 | mpal 暂在 `meng-engine/mpal`，包名 `mcpplibs.mpal` 不变 |
| D-294 | Live Design 分内核（mlibs）、适配器（各领域）、产品（仓库 `ldesign`，层 4） |
| D-295 | 依赖按 git 的提交，不发布到索引；每个仓库一张根表，成员继承 |
| D-296 | 版本列车与仓库表是 mui 里的数据；根表由工具生成 |
| D-297 | 新仓库不带历史；历史与内部资料在 mui，mui 是系统的入口 |
| D-298 | 每个仓库单 PR，PR 分支不改写历史 |
| D-299 | 每个仓库的 README 不超过 100 行，次序按 §4.3（lint `readme`） |
| D-300 | devtools 按层分开：通用的进 mlibs 的工具包，各仓库的检查随仓库 |
| D-301 | 作品与系统基准在 `showcase`，官网与文档站在 `site` |
| D-302 | 切换的条件是每个仓库的导出物在 mui 的 CI 里从零构建并通过测试；取代 D-232 的“过了发布门再拆” |
| D-303 | 第 11 条发布门按仓库写；仓库之间无环由 lint 按仓库表检查 |
| D-304 | 切换之前跨层的在制任务先收口；切换之后的任务在各自的仓库里做 |
