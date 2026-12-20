# 项目架构与仓库拆分的综合方案

状态：SP0–SP10 已完成（2026-12-18 起按 §8 的计划实施，2026-12-19 的节点 N7 验收：十一个仓库各自的 CI 与 `split` 车道的十一行在同一列车上通过）；十一个仓库的 `design` 分支在 mui 的 PR 合入后按从下到上的次序合入 `main`。第五版加 §8 的任务依赖、节点与多角度的验收（D-311、D-312）。沿革（2026-12-17；第三版。第二版按第一轮 review 改：设计器归产品、mui 保留、单 PR 到发布水平才合入、两个组件作品随 omui、总入口归工具链；第三版：产品定名 Meng Studio（仓库 `mstudio`）、总入口定为 `meng`、十个仓库已建、加 §13 的多视角自我 review 与它带来的改动；第四版：仓库已公开，加 §4.5 每个仓库的目录布局）。基线：`6fb0adb0`（PR #1）。决策：D-291–D-312。上级：[0.1.0 顶层方案](2026-11-26-release-0.1.0-top-level-design.md)、[omui 与 meng 的顶层设计](2026-11-18-omui-meng-top-level-design.md)。本文取代后者 §3 的“先达标再拆、三层三个仓库”（D-232）与 0.1.0 方案的第 11 条门的写法，沿用它的三层依赖规则（D-231）。并入：[工具链的四层](2026-11-26-toolchain-four-layers-design.md)（RL7）是本文 §5.1 的前置。

## 0. 核心点（review 入口）

1. **一个组织、十一个代码仓库。** 项目拆到 `meng-engine` 组织下，每个品牌一个仓库；hanim 在 `Sunrisepeak/hanim`；mui 原样保留（历史、内部资料与整个系统的入口），以后改为私有（§4）。
2. **omui 是 meng 的 UI 框架**，可以单独使用。对外的层级是 meng ⊃ { mlibs、mpal、mrender、hanim、omui、oweb、mstudio、gongfu }。
3. **Live Design 是一个产品，独立成仓库：Meng Studio**（`meng-engine/mstudio`，§3.3）：内核在 mlibs（与领域无关）；omui 只留运行时要的最小底座（设计器的槽、源的接口、增量求值、回放的播放）；设计器本身——各种场景的适配、动词与目录、开发宿主、界面——都归产品。
4. **依赖只按 git 的提交**，不发布到 mcpp-index。每个仓库的根清单有一张表钉住下层仓库的提交；整个系统的一组提交记在一个数据文件里（版本列车，§6）。
5. **先在 mui 里收敛，再一天切完。** 切换之前 mui 是唯一的事实来源；每个目标仓库的导出物在 mui 的 CI 里各自从零构建并测试，全绿才切（§7、§8）。
6. **真正的工作量在横切系统**：`tools/devtools`（27,509 行，一个包）、系统基准、文档、CI 与 901 条跨仓库的路径依赖；各项目自己的代码几乎不用动（§5）。
7. **每个仓库同一个形状**：单 PR（交叉验证，到发布水平才合入与发布）、README 不超过 100 行、自己的 `AGENTS.md`、STATUS 与车道（§4.3）。

## 1. 事实（2026-12-17，从清单与目录读出）

- 工作区 177 个成员；`.cpp` 与 `.cppm` 共 385,536 行；PR #1 改动 3,534 个文件。`meng-engine` 组织建于 2026-11-26（免费方案）；2026-12-17 建了十个仓库（`mlibs`、`mpal`、`mrender`、`omui`、`gongfu`、`oweb`、`meng`、`mstudio`、`showcase`、`site`），同日公开，各有一个种子提交（许可与一行 README）。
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
- mcpp 的能力（2026.11.27.1；本仓库尚未用过，2026-12-17 在一个临时的两仓库工程里试过下面三条）：git 依赖写 `tag`、`branch` 或 `rev`，键选择仓库里的哪一个包（没有子目录参数）。试过的：① 根的 `[workspace.dependencies]` 写 `git` 加 `rev`，成员写 `x.workspace = true`，构建通过；② 同一个仓库的两个包钉在两个提交上，根的声明胜出并给出警告；③ 根表里 `path` 加 `override = true` 替换一个由 git 依赖请求的包，本地未提交的改动生效；④（mcpp 2026.12.13.2）根清单只有 `[workspace]`、成员在 `modules/` 下、与项目同名的伞包在 `modules/<项目名>/` 的仓库，上层按键取到伞包与它的子包（父包与子包同时出现时子包的键加引号）。
- `Sunrisepeak/Hanim` 已存在：2024 年的代码（xmake），与现在的 hanim 无共同历史。
- 工具链落后于最新发布：mcpp 2026.11.27.1（最新 2026.12.13.2）、mtest 0.11.3（0.11.6）、mcpplibs.os 0.4.8（0.4.13）、cmdline 0.0.3（0.6.0）。
- 钉住的 mcpp 2026.11.27.1 在 2026-12-17 已不能构建 `meng.video` 与 `meng.video.webm`：一个第三方包对 `mcpplibs.os` 的范围请求（`^0.4.7`）随索引解析到 0.4.14，它带来的 openkal 0.27.1 要求 mcpp ≥ 2026.12.13.1。`mcpp.lock` 不提交，所以传递依赖里的范围会随索引浮动。
- （2026-12-18）mcpp 2026.12.13.2 只在规划它的工作区里解析 `x.workspace = true`：一个路径包若不是那个工作区的成员，它的继承条目被拒绝（mcpp#714 当时选了拒绝）。成员的构建程序在 mcpp 另合成的工作区（`target/.build-mcpp/host/`）里规划，树外的消费者按路径取包，两者都会碰到；本仓库带 `build.mcpp` 的成员几乎都经过这里。把全部依赖收进根表（D-311 的第一种写法）因此在 SP3 之后的全量里失败（`mrender.vector` 的构建程序、树外的探针），已撤回；上游 mcpp#1099（最小复现：三个成员与一个树外工程）。

## 2. 已定的前提（2026-12-17）

| # | 前提 |
|---|---|
| 1 | omui 是 meng 游戏引擎的 UI 框架 |
| 2 | mrender、mpal、oweb、gongfu 各自一个仓库，在 `meng-engine` 下；作品合成一个仓库，只依赖 omui 的两个（Markdown 墙、风格画廊）作为框架的组件作品先随 omui，内部分开 |
| 3 | hanim 在 `Sunrisepeak/hanim`；包名带 `sunrisepeak`，模块名以 `hanim` 开头 |
| 4 | 不发布到 mcpp-index；依赖按 mcpp 的 git 加分支或提交 |
| 5 | 历史留在 mui；新仓库与它们的 PR 不带原来的提交历史 |
| 6 | 内部资料（设计、决策、STATUS）留在 mui；mui 不删，以后改为私有 |
| 7 | 每个仓库单 PR：各仓库的 PR 交叉验证，一个仓库到了可以发布的质量才合入与发布；README 简洁，100 行以内 |
| 8 | 先在 mui 里收敛，导出演练全绿后一次切完 |
| 9 | Live Design 的设计器归产品，不归框架；omui 只留提供给运行时的最小底座 |
| 10 | 工具链的总入口属于工具链（倾向命令 `meng`），不并入 Live Design 的产品 |
| 11 | 工具链跟随最新的 mcpp（2026-12-17：2026.12.13.2） |
| 12 | 产品叫 Meng Studio，仓库 `mstudio` |
| 13 | 仓库现在就建、现在就公开（2026-12-17 已建、已公开） |
| 14 | 工具链的总入口：命令 `meng`，包 `meng.cli` |

## 3. 项目架构

### 3.1 层与依赖规则

三层只许向下（D-231）不变；仓库是对层的细分，仓库之间同样无环，测试依赖也算。

```
层 0  mpal   mlibs                      通用库、纯接口、Agent 内核、工具内核
层 1  mrender                           渲染
层 2  hanim                             动画
层 3  omui   gongfu                     UI 框架；格斗框架（只用到层 0–2）
层 4  oweb   mstudio   meng             站点框架；Live Design 的产品与设计器；游戏核心层与工具链总入口
层 5  showcase   site                   作品与系统基准；官网与文档
元    mui                               历史、内部资料、版本列车、多仓库工作区、系统级的门
```

基础层 = 层 0–2，框架层 = omui、oweb，引擎层 = meng、gongfu，其上是产品与作品（mstudio、showcase、site；site 用到 mstudio）。Meng Studio 既是产品也是 omui 上每个应用的设计器，与 oweb 同在层 4（2026-12-18 修订）；整个系统叫 Meng Engine（ME），`meng` 仓库是它的游戏核心层。lint `project-dag` 改为按仓库表检查（§8 的 SP1）。

### 3.2 每个项目的核心与功能点

| 项目 | 核心（一句话） | 功能点（现有的包） | 标注 |
|---|---|---|---|
| mlibs | 与领域无关的通用库、纯抽象接口与通用工具链 | Agent 内核与工具内核（`agent`、`control`、`control.gen`、`cts`）；声明数据（`json`、`xdef`、`ts`）；`math`、`geom`、`memory`、`utils`；文字栈（`text` 及字体与裁剪、`unicode`、`layout`、`markdown`、`i18n`）；`rhi`（纯接口）与 `shader`；`simulation`、`dynamics`、`pipeline`；工具库（`build`、`compose`、`delivery`、`project`）；`image` | 稳定与预览 |
| mpal | 按用途划分的系统服务，每个平台一份 | 通知、选择、传输、启动、偏好、D-Bus | 预览 |
| mrender | CPU 与 GPU 同源、Web 优先、像素可供 Agent 审查的渲染引擎 | 显示列表与 CPU 参考光栅（`raster`、`display`）；渲染图（`graph`、`frame`）；`vector`、`effect`、`mesh`、`particle`、`text`；终端的字符格（`cells`）；后端 `rhi.sdl`、`rhi.webgl`、`rhi.webgpu`；`scene`、`asset`；CTS；`tool` | 稳定与预览 |
| hanim | 可组合、Agent 原生的动画引擎，一套能力支撑 UI 动画、视频与游戏动画 | 核心（取值、曲线与通道，引擎，时间线与导演，`agent`）；`modules/`：`visual`（通向 mrender）、`rhi`、`skeleton` 与它的 CTS；`apps/hanim`（命令 hanim） | 稳定 |
| omui | 一棵语义树同时驱动像素、强动画、无障碍、Agent 与测试；meng 的 UI 框架 | 语义树、内核与视图（`semantic`、`core`、`view`、`viewdoc`、`expr`）；组件（`ui.base`、`ui.canvas`、`ui.markdown`、`ui.timeline`）；`theme`；脚本（`lang`、`lang.js`、`lang.ts`）；宿主（`host.sdl3`、`host.sdl3.gpu`、`host.web`、`host.terminal`、`host.headless`、`host.android`）；`accessibility` 与桥；`agent`、`mcp`；设计器的槽与源的接口（在 `player`）；`gen`、构建插件 `omui.build`、`cli`、`entry.player`、`entry.launcher`、`player`、`sdk`；`abi`、`native`、`reflect`；CTS；示例与模板 | 稳定与预览 |
| oweb | 一棵语义树发布成站点，人、搜索引擎与 Agent 各按自己的方式读 | 路由与内容管线（`oweb`）；`reader`；`rules`；`shell`（搜索与外壳）；三个预设 | 预览 |
| mstudio（Meng Studio） | Live Design 的产品：应用即设计器，人与多个 Agent 在同一份设计上工作，过程可以回放成作品 | 见 §3.3 | 预览 |
| meng | 人和 Agent 地位对等地开发与游玩的 Agent 原生游戏引擎系统 | 内核：`matter`（规律与实验室）、`cellular`、`dynamics`、`field`、`particles`、`nav`、`audio`、`video`、`input`；游戏层：`world`、`runtime`、`playtest`、桥 `meng.ui`；工具链总入口（`xtools`、检查器、试听） | 预览与实验 |
| gongfu | 确定性、可回滚、角色即数据的格斗游戏框架 | `rules`、`data`、`present2d`、`studio`、伞包 | 实验 |
| 作品 | 验证线：每个作品是真实可用的东西 | Quay（3D）、Kiln（2D）、Glade、Swarm、格斗、砖块、Markdown 墙、风格画廊、宣传片；系统基准与对手并排 | 各自的标注 |
| 官网 | 一个页面的演出加最小文档集 | `site`；`docs/` 的站点 | 预览 |

横切的契约不随拆分改变：六个 Agent 原语与八个原生性质（CTS 在契约 owner 处）、xdef 的声明数据、能力只有一个 owner、CPU 是 GPU 的参考、`std::expected` 的错误、每个公开 API 的 L0–L4。

### 3.3 Live Design：底座、产品与它的仓库

事实（2026-12-17，读源码）：`import omui.designer` 只出现在它自己的测试、官网与示例 13 的测试、开发宿主和 xtools 的一个测试里。播放器不认识设计器，只留了一个槽（`omui::player::provide_designer`），设计器在程序启动时自己登记；入口播放器经 `design` feature 把它链接进来（没有源文件），release 不带它（D-149）。所以设计器已经是一个提供者，不是框架的一部分；把它留在 omui 的只是两条清单上的边（入口播放器的 `design` feature、`omui.lang.js` 的测试依赖）和 `omui` 命令行对 `design` 目录的引用。

| 部分 | 是什么 | 现在在哪里 | 去向 |
|---|---|---|---|
| 内核 | 历史（提交、分支、标签）、源的契约（`mlibs.agent.sources@1`）、工作区、认领、回放的格式（`replay@1`） | `mlibs.agent`（被 40 多个包使用） | 留在 mlibs |
| 底座（运行时要的最小一组） | 设计器的槽；播放器给设计器的源的接口（`sources`、`text`、`edit`、`commit_edits`、`discard_edits`）；组件级的增量求值（≤ 1 帧）；呈现用的槽与替身；回放的播放（Replayer，release 带着）；`omui.config.ts` 里设计器与开放程度的设置；`ui.*` 的 Agent 面 | `omui.player`、`omui.lang.js`、`omui.view`、`omui.sdk`、`omui.agent` | 留在 omui，另加**槽的一致性测试**（契约的 owner 持有，任何设计器都要过：编辑到像素的帧数、提交与丢弃、拒绝时的出路） |
| 设计器（各种场景的适配） | `design.*` 的动词与目录、历史的动词、预览与变体、工作的呈现（改动处的圈）、演出的测量（`design.show`）；TS 应用、C++ 应用（开发宿主）、视图文档各一种源 | `omui.designer`（源 1,969 行）、`omui.agent` 的 `design.ops.xdef.ts`、`omui.entry.devhost`、`omui.cli` 的 `design` 命令 | **产品** |
| 产品的其余 | 带设计器的开发播放器（程序）；跨领域的工作区与画布、多 Agent 的标识与认领的界面、历史的浏览、回放的编辑与导出、演出成片；Live Design 的评测任务、示例与指南 | 示例 13、devtools 的 `eval` 的一部分；界面（D-151、D-160）多数尚未实现 | **产品** |
| 呈现 | 导演；回放的播放 | `hanim.timeline`；`omui.sdk` | 留在各自的 owner |

- **判据**：运行时要的留在框架，开发时才有的归产品。发布的应用带着的只有回放的播放与（按配置）生成，它们留在 omui；设计器发布时本来就不在。
- **`omui dev` 不变**：omui 的命令行不依赖产品；它按贡献清单找“开发播放器”的提供者，装了产品就启动带设计器的那个，没装就是只有热重载与 Agent 端点的开发模式，并说出怎样装上。对外分发的工具包里两者都在，所以“应用即设计器、开发模式默认可视”（D-149）的体验不变。
- **别的领域**：动画（`hanim.studio`）、格斗（`gongfu.studio`）、引擎的工具各有自己的主体；产品里为它们写的适配是产品的包，各自声明依赖。产品因此在引擎之上（层 5），官网用到它。
- **要切的边**（§8 的 SP8，在贡献清单做成之后）：入口播放器的 `design` feature 与 `omui.lang.js` 的测试依赖改为对槽的一致性测试的替身；`design.ops.xdef.ts` 与 `omui design` 命令随设计器走；`omui dev` 改为按清单找提供者；xtools 的工作区组合（它的测试导入设计器）随设计器走。
- **名字**（已定）：范式仍叫 Live Design；产品叫 **Meng Studio**，仓库 `mstudio`，包 `mstudio.*`，命令 `mstudio`，总入口下是 `meng studio`。对外的操作名不变：`design.*` 与 MCP 的 `design_*` 是协议的一部分。

## 4. 仓库拆分

### 4.1 仓库表

| 仓库 | 来自 mui 的路径 | 包 | 依赖的仓库 |
|---|---|---|---|
| `meng-engine/mlibs` | `modules/base`（除 `mpal`）、`modules/gfx`、`modules/content`；devtools 的通用部分；`tests/features` | 38 + 工具包 | — |
| `meng-engine/mpal` | `modules/base/mpal` | `mcpplibs.mpal` | — |
| `meng-engine/magent` | `modules/projects/magent`（2026-12-20 由 mlibs 的 `agent`、`control`、`agent/cts` 移出，D-326） | `meng.agent`、`meng.agent.control`、`meng.agent.cts`、工具包 | mlibs |
| `meng-engine/mrender` | `modules/projects/mrender`、`tests/size/yard` | 20 | mlibs |
| `Sunrisepeak/hanim` | `modules/projects/hanim` | 9（`sunrisepeak.hanim`、`sunrisepeak.hanim.*`） | mlibs、mrender |
| `meng-engine/omui` | `modules/projects/omui`（除 `designer`、`entry/devhost`）、`mcpp/`、`examples/`（除示例 13）、`tests/size`（除 `yard`）、`tests/plugins`、两个组件作品（`showcase/markdown-wall`、`style-gallery`）、omui 的文档 | 约 50 | mlibs、mpal、mrender、hanim、规范 |
| `meng-engine/gongfu` | `modules/projects/gongfu` | 5 | mlibs、mrender、hanim |
| `meng-engine/oweb` | `modules/projects/oweb` | 4 | mlibs、omui |
| `meng-engine/mstudio` | `omui/designer`、`omui/entry/devhost`、`design` 的目录与命令、示例 13、xtools 的工作区组合、Live Design 的评测 | 约 6 | mlibs、hanim、omui；为引擎写的适配另依赖 meng |
| `meng-engine/meng` | `modules/projects/meng`、`modules/projects/xtools` | 26 | mlibs、mrender、hanim、omui |
| `meng-engine/showcase` | `showcase/`（除两个组件作品）、`tests/bench`、对手 | 约 18 | 以上全部 |
| `meng-engine/site` | `site/`、`docs/` 的站点 | 1 | omui、oweb、meng、mstudio |
| `meng-engine/.github` | 组织主页、共用的工作流 | — | — |
| `Sunrisepeak/mui`（元） | 原样保留；之后只改 `.agents/docs`、版本列车、多仓库工作区、系统级的门 | — | 全部（只在工作区里） |

规范仍在 `openlifa`（openmui、openas）；`mwrap`、`os`、`cmdline`、`mtest` 仍在 `mcpplibs`；`spec/` 子模块改成对 `openlifa/openmui` 的 tag 的 git 依赖。

### 4.2 包名、模块名与地址

- 包名是品牌名，与组织无关：`mlibs.*`、`mrender.*`、`omui.*`、`oweb.*`、`meng.*`、`gongfu.*`、`xtools.*` 不改。
- hanim 的九个包统一成 `sunrisepeak.hanim` 与 `sunrisepeak.hanim.<名>`，模块名仍是 `hanim`、`hanim.<名>`（清单的 `primary-module` 写明，现在的伞包已是这样）。“包的身份就是主要模块名”这条规则对它是写明的例外。
- mpal 的包名保持 `mcpplibs.mpal`。
- magent 的包采用系统的命名空间 `meng`：主模块 `meng.agent`（命名空间 `meng::agent`）、`meng.agent.control`（`meng::agent::control`）、`meng.agent.cts`；仓库名是 magent（D-326）。项目的根包按身份命名，目录按项目命名，lint `layout` 认项目根。
- 清单里的 `repo`、文档里的地址（170 个文件提到 `Sunrisepeak/mui`）、官网的 Pages 地址（现在是 `sunrisepeak.github.io/mui/`，站点的基路径与预算检查依赖它）在导出时改写。

### 4.3 每个仓库的形状

```
<仓库>/
  README.md  README.zh.md   ≤ 100 行
  AGENTS.md                 本仓库的规则，≤ 60 行；系统的规则引用公开的那一份（§4.4）
  STATUS.md                 本仓库的任务与红灯，≤ 200 行
  LICENSE  .clang-format  .xlings.json
  mcpp.toml                 只有 [workspace]、工具环境与钉住范围请求的覆盖（§6 第 6 条）
  <仓库>.project.xdef.ts     仓库与项目的身份，一个文件：一句话、标注、层、依赖的仓库、包、程序（§4.6）
  modules/                  库的成员：路径就是包名的后几段（lint layout 不变）
  tools/                    项目的命令入口、生成器、本仓库自己的检查
  examples/  templates/     有的才有
  tests/                    跨成员的系统测试、体积样例、树外的消费者探针
  docs/                     用户文档；docs/skill.md 是给 Agent 的那一页（清单的 agent_skill_doc）
  media/                    README 与文档的图，由测试生成
  .github/                  车道数据（ci.lanes.xdef.json）与对共用工作流的引用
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

**布局规范（D-327，2026-12-20 起）**：项目的核心在仓库根，具体模块在 `modules/`，用户程序在 `apps/`，`tools/` 只放本仓库的开发工具。magent 按它建立，hanim 已按它收敛（2026-12-20）；mrender 与其余仓库按它收敛（各为一项任务）。

```
<仓库>/
  mcpp.toml                 [workspace]；核心包在根时也是它的 [package]（mpal、magent）
  <仓库>.project.xdef.ts     身份；<产品>.ops.xdef.ts 是核心的操作目录（有的才有）
  src/                      核心：根包，主模块即项目的模块名；内部职责为 src/<职责>/，用 feature 选择
  modules/<名>/             具体模块：每个是一个包并写明理由（依赖、平台、许可、构建阶段、闭包或单独发布的隔离）；可带自己的 cts/、tests/、目录
  apps/<程序名>/            面向用户的程序：库（命令树）加薄的程序，命令行与 MCP 由目录导出；目录以程序名命名（lint `layout`）；只有总入口与 Meng Studio 依赖它的库
  tools/devtools/           本仓库自己的开发工具（检查、CI），不发给用户，也不被仓库外依赖
  examples/  tests/  docs/  media/
```

- 核心只依赖下层仓库的核心级包；默认的闭包里没有设备、窗口或大型第三方库。
- Agent 原生的能力（状态、观察、控制、时间）属于核心的数据模型，始终存在；接到 Agent 协议的那一层是名为 `agent` 的 feature，目录文件在它所暴露的包的清单旁边。
- 跨项目的桥归上层项目，放在它的 `modules/`（hanim 的 `modules/visual` 通向 mrender）。

**单 PR，到发布水平才合入**：`main` 上只有一个种子提交（许可与一行 README）。导出物是分支 `design` 的第一个提交，开成该仓库的 PR #1；之后的工作都是这个 PR 上的检查点。各仓库的 PR 经列车交叉验证：一个仓库的提交要它自己的门通过，并且用到它的每个仓库在这个提交上通过。一个仓库到了可以发布的质量与级别才合入 `main` 并发布，次序自下而上（下层没合入，上层不合入）。下层的提交被上层钉住，所以 PR 分支不改写历史（不 rebase、不强推），合入用合并提交、不压缩（压缩之后被钉住的提交不在 `main` 上）。仓库现在是私有的；公开时若还没合入，默认分支设为 `design`，来访者看到的不是空仓库。

**omui 仓库内部分三块**：框架（语义树、视图、宿主、脚本、工具）、组件库（`components/`：`omui.ui.*`）、组件作品（`gallery/`：Markdown 墙、风格画廊）。组件与作品只用框架公开的接口，框架不依赖它们（lint）；组件库丰富之后可以独立成仓库，这三块的边界就是那时的切口。

**CI**：每个仓库推送只跑 lint；车道按提交信息的 `CI:` 选（D-254 不变）；另有一个夜间作业用下层仓库各自分支的最新提交构建，提前发现断裂。一个仓库的 CI 只跑它自己的成员的测试，下层作为依赖构建、不重跑下层的测试；下层的构建结果按它的提交缓存。hanim 在个人账号下，组织的密钥与机器人到不了它，它的合并与列车升级单独做。

**仓库是公开的**（2026-12-17）：跨仓库取依赖不要凭据，Actions 与 Pages 不受私有仓库的限额。mui 以后改为私有时这些约束落到它身上（组织与账号都是免费方案：私有仓库的 Actions 分钟有限额、不能发布 Pages），所以系统级的矩阵在那之前移到各仓库与公开的工作流里。

### 4.4 mui

- **原样保留，不删代码**；切换时打 tag `pre-split`，之后它的代码不再改（lint 拦住），事实来源是各个新仓库。以后改为私有。
- **内部资料**：`.agents/docs`（设计、D-1 起的决策、STATUS 与归档）留在这里并继续在这里写。
- **系统的入口**：版本列车 `train.xdef.json`、仓库表 `repos.xdef.ts`、多仓库工作区（各仓库并排检出，根清单把跨仓库的包指回本地路径）、系统级的门（平台表、声明台账、发布门的对账）。
- **分发包在这里按列车组装**：对外的工具包（`omui`、带设计器的开发播放器、开发宿主、总入口 `meng`）取自几个仓库，没有一个代码仓库能装下它而不向上依赖；候选（第 10 条门）由工作区按列车产出。
- **改为私有带来的两件事**：整个系统的规则（现在的 `AGENTS.md`）要有一份公开的，放 `meng-engine/.github`，各仓库的 `AGENTS.md` 引用它；公开仓库的代码注释里的 D 编号指向私有的记录，对外要么保留为编号、要么在各仓库的 `docs/` 里留一页它用到的决策的摘要。

### 4.5 每个仓库的目录布局

**规则**（每个仓库相同）：

1. 根下只有 §4.3 的那几样；库的成员都在 `modules/` 下，根下的目录不超过九个。
2. 路径就是包名的后几段，分组目录不进包名（现在的规则）。从 mui 到新仓库的映射是去掉 `modules/projects/<项目>/` 这一段；mlibs 的路径一条不变（`modules/base/math` 仍是 `modules/base/math`）。
3. 与项目同名的伞包在 `modules/<项目名>/`（gongfu、hanim、oweb；omui 的伞包叫 `omui.sdk`，在 `modules/sdk`）。根清单只有 `[workspace]`。
4. 项目一级的命令入口与生成器在 `tools/`（RL7 的 T2）；只属于一个模块的工具留在那个模块旁边（`modules/timeline/tool`、`modules/kernel/video/tool`）。本仓库自己的检查是 `tools/devtools`，建在 mlibs 的工具包之上。
5. 只有一个包的仓库，根就是包（mpal、site）。
6. 仓库表 `repos.xdef.ts` 逐条记“从哪里到哪里”，导出按它做；下面列的就是这张表的内容。

**mlibs**

```
modules/base/     agent(+cts) build compose control(+gen) cts delivery dynamics geom image json
                  math memory pipeline project simulation ts unicode utils xdef(+tool)
modules/gfx/      rhi(+cts) shader(+rules)
modules/content/  i18n(+cldr) layout markdown text(+fonts/{arabic,emoji,han,mono}, harfbuzz, subset)
tools/devtools/   mlibs.devtools：lint 的内核与通用规则、govern、ci 与车道、api、docs、closure 与 consumer 的内核
tools/ci/         允许清单里的脚本（gpu.sh 等）
tests/            features（feature 选分区的样例）、consumers/features
```

**mpal**（根就是包 `mcpplibs.mpal`）

```
src/  tests/  docs/  mcpp.toml
```

**mrender**

```
modules/   display raster graph frame                               显示列表、CPU 参考、渲染图
           vector effect mesh(+gpu(+cts)) particle(+gpu) text cells   渲染特性
           scene asset
           rhi/{sdl,webgl,webgpu}                                    后端
           cts
tools/tool/        mrender.tool（命令 mrender）
tests/             size/yard、保真度的场景与基线
media/  docs/
```

**hanim**（`Sunrisepeak/hanim`）

```
mcpp.toml  src/   核心 sunrisepeak.hanim（import hanim）：core/ 始终在；object … engine（默认）、timeline、agent 按 feature
modules/          visual（通向 mrender 的桥，含 hanim.render.vector） rhi skeleton(+cts)
apps/hanim/       sunrisepeak.hanim.studio（命令 hanim：主体 document 与 timeline）
tools/            devtools  consumers/{core,features,play,api-probe}
tests/  docs/  media/
```

按 D-327 收敛（2026-12-20）：hanim.core、hanim.timeline 并入根包（`default-features = false` 即核心），control 并入 `agent` feature，render-vector 并入 `modules/visual`，`hanim-timeline` 并入命令 `hanim`；在 mui 中它的目录与仓库一一对应。

**omui**（内部三块：框架、组件库、组件作品）

```
modules/      semantic core view viewdoc expr theme agent abi native reflect player cts
              sdk（伞包，import omui） accessibility(+bridge) lang(+js, ts)
              host/{headless,sdl3(+gpu),web,terminal,android}
              entry/{player,launcher}
components/   base canvas markdown timeline              omui.ui.*
gallery/      markdown-wall style-gallery                omui.gallery.*
tools/        cli gen mcp build（构建插件 omui.build，原 mcpp/build）
              devtools（浏览器与 AT-SPI 的驱动、check、应用的基准）
examples/     01-hello-im … 12-notes
templates/    原 sdk/templates
tests/        size/{terminal,terminal-agent} plugins consumers/omui-hanim
docs/
```

**gongfu**

```
modules/   gongfu（伞包） rules data present2d
tools/studio/      gongfu.studio
tests/  docs/
```

**oweb**

```
modules/   oweb（伞包与命令的主体） reader rules shell
templates/         三个预设（docs 等）
tests/  docs/
```

**meng**

```
modules/kernel/   matter(+lab, cts) cellular(+present, rhi(+cts)) dynamics field particles
                  audio(+device, timeline) video(+tool, webm)
modules/game/     input nav(+cts) world runtime playtest ui（桥）
tools/            cli（meng.cli，命令 meng；原 xtools） inspector audition devtools
tests/            consumers/meng
docs/
```

**mstudio**（Meng Studio）

```
modules/   designer（mstudio.designer：design.* 的动词与目录、历史、预览与变体、工作的呈现、演出的测量）
           workspace（几个领域的源放进一个工作区；原 xtools 的一部分）
           adapters/<领域>/（以后为各领域写的适配，各自声明依赖）
tools/     cli（命令 mstudio） devhost player（带设计器的开发播放器）
examples/  live-design（原示例 13）
tests/     eval（Live Design 的评测任务）
docs/
```

**showcase**

```
works/    quay(+play, window) kiln(+window) glade/headless swarm/{headless,window}
          fighting(+headless) widget-breakout(+headless) promo-video        showcase.<名>
bench/    系统基准（showcase.bench）、competitors(+apps)、*.bench.xdef.json
docs/     benchmarks
```

**site**（根就是包 `site`）

```
app/  brand/  design/  media/  tests/     官网那一页
build.mcpp  omui.config.ts  oweb.config.ts  delivery.budget.xdef.json  mcpp.toml
docs/     文档站自己的内容（en、zh）；各项目的文档包在构建时取
```

**mui**（元；原来的树不动）

```
.agents/docs/  AGENTS.md          内部资料
train.xdef.json  repos.xdef.ts  版本列车与仓库表
workspace/                        多仓库工作区：生成的根清单；各仓库的检出不入库
docs/release.*.xdef.json          平台表与声明台账
```

mui 根下 `tools/` 的其余按 owner 分：`tools/lint` 的规则数据（能力的 owner、许可、脚本的允许清单）每个仓库一份；`abi_c99.c` 随 `omui.abi`；`tools/eval` 的任务按主体分（动画短片与 Live Design 的随 mstudio，冷启动的随各自的主体）。

### 4.6 声明数据只有一种写法

事实（2026-12-17）：仓库里有 149 个 `.xdef.ts`、122 个 `.xdef.json`、6 个 `.xdef.jsonl`。只有 16 个 TS 旁边提交着同一份数据的 JSON 快照（项目的身份 7、物质 5、规则档 3、外观 1）；133 个只有 TS（契约、操作目录、音乐、风格、主题等，快照在构建时产生）；106 个只有 JSON，其中多数是程序写的（评估报告 38、基准、对比、回放），一部分是程序也要改的（预算、平台表、视图文档），少数是人写的（车道、任务、测试夹具）。读身份的 lint、`split` 与 `ci plan` 都在 devtools 里，而 devtools 已经链接求值器（`mlibs.xdef.tool` 带着 `mlibs.ts`），所以那 16 个快照不是读取所必需的。

规则（D-310，提议）：

1. **谁写决定形式。** 人（和代人写的 Agent）写的声明一律是 TS（`<名>.<种类>.xdef.ts`，`mlibs/define`）；程序写的记录一律是 JSON 或 JSONL。一个文件只有一种写入者：人和程序都要改的（预算、平台表、视图文档）是 JSON，因为程序不能安全地改写 TS。
2. **同一份数据不提交两种形式。** TS 的快照在构建目录里，不入库；读它的工具经 `mlibs.ts` 求值（在最底层，不要外部工具，沙箱里确定地求值）。16 个提交的快照删去，lint `data-format` 里“快照是否最新”的检查随之不再需要。
3. **仓库的根只有一个身份文件。** 不新增 `repo` 这个种类：`project` 的身份加上层与仓库的地址，`dependsOn` 已有；每个仓库正好一个 `<仓库>.project.xdef.ts`（mlibs、showcase、site 新写；xtools 的并入 meng 的）。
4. **mui 里的两个文件各按这条规则**：仓库表是人写的，`repos.xdef.ts`；列车是 `sync` 写的，`train.xdef.json`。
5. **人写的 JSON 逐个迁到 TS**（车道、评测任务、测试夹具等），在 SP5、SP6 里随所在目录一起做；改之前先确认它没有程序这个写入者。
6. **对外的规范形式仍是 JSON 快照**（D-139）：不带我们工具链的读者（别的工具、别的语言）读的是 `xdef` 命令导出的快照，协议与格式标识不变。

## 5. 横切系统的归属

### 5.1 `tools/devtools`（27,509 行）

| 部分 | 行 | 去向 |
|---|---|---|
| lint（规则内核与通用规则） | 3,438 | mlibs 的工具包；层级表、项目表、允许清单改成各仓库的数据 |
| `govern`、`ci` 与车道、`api`、`docs` | 1,810 | mlibs 的工具包 |
| 浏览器、CDP、AT-SPI 的驱动 | 2,536 | omui |
| `check`（站点、接管、滚动、分发、无障碍、Android、Pages） | 4,690 | omui 为主；站点的（`site` 页面工具与 `check site`）随 site；`check size` 与预算的种类进 mlibs 的工具包（分析是 `mlibs.size`） |
| `bench`（应用、站点、窗口、Material 3） | 3,850 | 全部随 showcase（`showcase.devtools`）：对手的运行时都在它的 `bench/competitors`，一处钉住；页面驱动取 omui 的 `omui.devtools.browser` 与 `cdp` |
| `eval`（冷启动、任务、热重载、动画、对局） | 2,518 | 随 mstudio（`mstudio.devtools`）；对局驱动的是 showcase 的格斗作品，共用评测的会话与台账，留在 eval 里 |
| `closure`、`consumer` | 1,952 | 检查的内核进 mlibs，各项目的条目是数据 |
| `release`、台账、平台表 | 1,419 | mui |
| 其余（媒体、改名、对比、GPU） | 1,135 | 随各自的 owner |

每个仓库经 git 依赖取 mlibs 的工具包，自己的检查是自己仓库里的一个主体（D-312）：`mcpp run` 不运行依赖里的程序，所以每个仓库有一个薄程序 `<仓库>-devtools`（`tools/devtools`，包 `<仓库>.devtools`），它是 `mlibs.devtools` 的命令加本仓库自己的检查；`mlibs.devtools` 自己的程序是 `mlibs-devtools`，仍在 `tools/devtools`，所以 `-p tools/devtools` 的写法不变。mui 的部分在根下的 `system/`（包 `meng.system`，程序 `meng-system`；mui 的 `tools/` 落到 mlibs，所以不放在那里），切换之前它把各仓库的检查合起来跑整棵树。这是 RL7 的 T0–T2；RL7 的 review 与 RL8 成为切换的前置。

### 5.2 其余

| 现在 | 去向 |
|---|---|
| `mcpp/`（`omui.build`） | omui |
| `examples/`（12 个，指南的代码块引用它们） | omui |
| `tests/bench`、对手 | showcase |
| `tests/size`、`tests/plugins`、`tests/features`、`tools/ci` 的消费者探针 | 按依赖归位：终端的体积样例与插件样例随 omui，`yard` 随 mrender，`features` 随 mlibs，探针随各自的项目（§4.5） |
| `docs/`（指南、参考） | 各项目的随项目，各是一个数据包（成员）；站点依赖这些包把它们组合起来 |
| `docs/release.platforms.xdef.json`、`release.claims.xdef.json` | mui |
| `.clang-format`、lint 的通用配置 | mlibs 的工具包写出并检查各仓库的副本 |
| 像素基线、README 的图片 | 随产生它们的测试 |

## 6. 依赖机制

1. **每个成员自己写来源；导出逐行改写下层仓库的**（D-311，2026-12-18 修订）。成员的 `[dependencies]` 等表照旧写 `path` 或版本；导出（SP7）把指向下层仓库的 `path` 改写成那个仓库的 `git` 与 `rev`，键、成员自己的字段（feature、`tools`、`host-module` 等）与行尾注释原样保留（`omui.devtools.deps` 的 `rewrite`）；列车推进时 `sync` 用同一个改写器换 `rev`，lint 检查同一个包在各成员里只有一个来源。根表的写法（每个来源只写一次、成员写 `x.workspace = true`）等 mcpp 在规划工作区之外也按“列出这个包的那个工作区”解析路径包的继承条目（§1 的事实，mcpp#1099）再用：改写器与 lint 对继承条目的读法已经备好。
2. **用 `rev`。** 提交固定，不需要提交 `mcpp.lock`；分支只在夜间作业里用。
3. **列车钉住整张图。** 一个仓库的各成员对同一个下层仓库写同一个 `rev`（lint 检查一个包一个来源）；下层包在它自己仓库的成员行里按同一列车的提交取下一层，所以一次构建里每个仓库只有一个提交，mcpp 不必在两个提交之间取舍（取舍时选构建的根的声明并警告）。
4. **版本列车。** mui 的 `train.xdef.json` 记每个仓库的一个提交；`sync` 按它改写各仓库成员行里下层仓库的 `rev`。一次升级自下而上：下层的提交进列车，上层各一个改写成员行的提交。
5. **本地同时改几层。** mui 的多仓库工作区把仓库并排检出，它的根清单列出各检出的全部成员（这样成员之间的 `path` 就在一个工作区里），根的 `[workspace.dependencies]` 用 `path` 加 `override = true` 把成员行里的 git 来源指回本地；一次跨层的改动是几个仓库里同名的分支加一次列车升级。
6. **范围请求由根钉住。** 传递依赖里的范围随索引浮动（§1 的事实），一组提交因此不足以复现一次构建。根的 `[workspace.dependencies]` 对被范围请求的包（`mcpplibs.os` 一类）写确切版本加 `override = true`（覆盖作用于整张图，不要求成员继承），列车同时记这些版本；`mcpp.lock` 是否改为提交见 §11。
7. **第三方的其余不变**：mwrap、os、cmdline、mtest、nlohmann.json 等仍按版本取；mwrap 迁到合集包是另一个检查点（合集目前不声明 Web 与 Android，`harfbuzz` 固定带 FreeType，先向上游补）。

## 7. 切换

1. 条件：§8 的 SP0–SP8 完成；每个目标仓库的导出物在 mui 的 CI 里从零构建并通过它的全部测试；系统级的预检用导出物通过。
2. 仓库与种子提交已有。自下而上推送：mlibs、mpal → mrender → hanim → omui、gongfu → oweb、meng → mstudio → showcase、site。每个仓库：种子提交，分支 `design` 上导出物的一个提交，开 PR #1，把它的提交写进列车，跑它的 CI，再推上一层。
3. `Sunrisepeak/Hanim`：原来的树打 tag `legacy-2024`，新的树作为一个 PR 替换它。
4. mui：打 tag `pre-split`，代码原样留着、不再改；PR #1 在此之前合入 `main`。之后改为私有（§4.4）。
5. 之后 0.1.0 方案剩下的任务在各自仓库的 PR 上做；发布门由 mui 的工作区按列车对账，第 11 条门改为“每个仓库的导出物各自从零构建并通过全部测试，导出物里没有内部资料”。

## 8. 实施计划（2026-12-18 起）

### 8.1 依赖关系与节点

```
SP0 工具链 ─► SP1 仓库表与仓库图 ─┬─► SP2 切边与改名 ─┐
                                  └─► SP3 依赖的来源 ─┴─► SP4 工具按仓库分开 ─┬─► SP5 目录归位 ───┐
                                                                             ├─► SP6 仓库的形状 ─┼─► SP7 导出演练 ─► SP9 切换 ─► SP10 合入前的 review
                                                                             └─► SP8 Meng Studio ┘
```

节点是一组任务的终点，每个节点在本机预检之后发起一轮 CI，由后台的监视取回，主线不等：N1 = SP0；N2 = SP1–SP3；N3 = SP4；N4 = SP5–SP8 与 SP7 的演练（`split` 车道每个仓库一行）；N5 = SP9（各仓库 PR #1 的 CI 与 mui 的整轮矩阵）。一个节点的矩阵以两轮为限（AGENTS §6）。

### 8.2 任务

| 任务 | 内容 | 完成的判据 |
|---|---|---|
| SP0 | mtest 0.11.6、`mcpplibs.os` 0.4.14、`mcpplibs.cmdline` 0.6.0（mcpp 2026.12.13.2 已在 2026-12-17 升好）；`mcpp clean --stale`；本机全量预检 | 全部成员通过；lint 0 |
| SP1 | 仓库表 `repos.xdef.ts`：每个仓库的地址、身份文件与“mui 路径 → 仓库路径”的映射；层与依赖的仓库只记在各仓库的身份里（单一 owner）。新写 mlibs、mpal、showcase、site 的身份；xtools 的身份并入 meng；hanim 与 omui 的身份去掉从未使用的 `meng.sim`、`meng.media`。lint `repo-dag`：每个成员与每个顶层目录恰属一个仓库；每条边（含测试、构建、feature、平台块）指向本仓库或身份声明的仓库；仓库图无环，层不升 | lint 0；`--self-test` 含新规则的用例 |
| SP2 | 改名一次改完：hanim 的子包 `sunrisepeak.hanim.<名>`（模块名不变）；`omui.showcase.*` → `showcase.*`，`omui.bench` → `showcase.bench`，`omui.site` → `site`；xtools → `meng.cli`（命令 `meng`）。切边：`meng.runtime` 的测试对 gongfu 的依赖 | lint 0（`legacy-import` 拦旧名）；所属成员与直接消费者的测试 |
| SP3 | 依赖的来源：成员各自写（根表的写法待 mcpp，§6 第 1 条）；`omui.devtools.deps`：逐行改写来源（导出与列车用）、按构建的读法读继承条目（lint、`release index`）；lint `manifest` 拦“继承了根表没有的键”与“根表里没人继承的条目” | 改写器的用例；lint 0；全量构建与测试结果与改动前相同 |
| SP4 | 工具按仓库分开（§5.1，RL7、RL8，D-312）：`mlibs.devtools` 是与仓库无关的部分；每个仓库一个薄程序 `<仓库>-devtools`；mui 的 `meng-system` 管发布门、台账、平台表、列车与导出。规则的数据（层级表、能力的 owner、允许清单）是各仓库的数据文件。贡献清单 `[package.metadata.<前端>]`：前端在构建时从依赖图生成登记表；层在它之上的提供者（`omui dev` 的开发播放器、`meng` 下的 gongfu 与 Meng Studio）在运行时从当前工程的依赖图发现，不在场时说出怎样加上 | `lint --self-test`；每个工具包只依赖它那一层；同一条规则在导出物里与在 mui 里结论相同；`omui` 与 `meng` 的用例不改就通过 |
| SP5 | 目录归位（§4.5、§5.2）：`mcpp/`、`examples/`、`tests/`、`docs/` 进各自项目的目录，使每个仓库的映射是少数几个前缀；`spec/` 改为 git 依赖 | 全量预检（D-317：由仓库表与导出完成，mui 里不搬目录） |
| SP6 | 每个仓库的 README（≤ 100 行，lint `readme`）、`AGENTS.md`、STATUS、车道数据与身份；声明数据按 §4.6 归到一种形式；lint `root-shape` 检查 §4.3 的根 | lint 0 |
| SP7 | 导出：`meng-system split <仓库>` 按仓库表复制、把成员行里下层仓库的 `path` 改写成 `git` 与 `rev`、改写地址，检查导出物里没有内部资料、没有越出映射的相对路径；CI 的 `split` 车道每个仓库一行 | 每行从零构建并通过全部测试 |
| SP8 | Meng Studio 立项（§3.3）：身份、README、Agent 面；槽的一致性测试进 omui；设计器、目录与命令、开发宿主、开发播放器、示例 13、工作区组合与评测归到它的目录；`omui dev` 按贡献清单找提供者 | 它的导出物构建并通过测试；没有它时 `omui dev` 仍能用并说出怎样加上；编辑到像素仍是 1 帧 |
| SP9 | 切换（§7）：各仓库分支 `design` 上一个导出提交，开 PR #1，列车记下提交；hanim 在 `Sunrisepeak/hanim` 以 PR 替换 2024 年的树 | 每个仓库 PR #1 的 CI；mui 的工作区按列车通过系统级预检 |
| SP10 | 合入前的整体 review（AGENTS §6 的角度）；结论写 STATUS 并改完 | mui 的 PR #1 可合入：lint 0、`--self-test`、`docs --check`、API 清单、矩阵全绿 |

次序按 §8.1。0.1.0 方案里跨层的在制任务（UI5、UI7、CF5）在 SP9 之前收口，免得带着跨仓库的改动切换。粗估 30–40 个检查点，SP1 之后按仓库表重估。

### 8.3 多角度的验收

| 角度 | 做法 | 机械的检查 |
|---|---|---|
| 架构 | 仓库图是数据（仓库表与各仓库的身份），边只向下；工具按层分开 | lint `repo-dag`；每个导出物各自从零构建 |
| 稳定性 | 依赖钉提交；PR 分支不改写；被范围请求的包由根钉确切版本 | 导出演练每个节点执行；lint 检查列车里的提交可达 |
| 优雅与简洁 | 每个仓库同一个形状；一个包一个来源；声明数据一种写法 | lint `readme`、`root-shape`、`manifest`、`data-format` |
| 用户体验 | `omui`、`omui dev`、`mcpp build` 与 `mcpp test` 的用法与输出不变；总入口 `meng`；缺 Meng Studio 时 `omui dev` 说出怎样加上 | 这些命令的用例不改就通过 |
| 兼容性 | 包名、模块名、协议与格式标识不变，只有 SP2 列出的改名，一次改完、不留别名 | lint `legacy-import`；API 清单只因改名而变 |
| 跨平台 | 四个一级平台的车道照旧；git 依赖的检出让 Windows 的路径更深 | 演练有 Windows 一行，导出最深的仓库 |
| 一致性与无感升级 | 同一个包在全部成员里一个来源；下层仓库的提交由列车的一步改写（`sync`）；构建命令在 mui 与各仓库里相同；mcpp 补上之后来源收进根表，一次升级只改一行 | lint 检查一个包一个来源；转换前后同一组成员的测试结果相同 |
| 测试覆盖 | 每个仓库的 CI 跑它全部成员的测试；槽的一致性测试由 omui 持有，产品在自己的 CI 里跑；新规则各有自测用例 | 演练每行“全部成员通过”；`lint --self-test` |

## 9. 风险

| 风险 | 说明 | 做法 |
|---|---|---|
| 跨层改动变贵 | 一次同时改三层的提交变成几个 PR 加一次列车升级；“跨层接口改动数”从未统计 | SP1 起每个节点统计；多仓库工作区；夜间对下层最新提交的作业 |
| 仓库多，每个都要 lint、CI、文档 | 十一个代码仓库 | 通用工具包与共用工作流；每个仓库同一个形状 |
| hanim 在链条中间、在个人账号下 | 组织的自动化到不了 | 列车升级里它是手工的一步 |
| 设计器出了 omui，编辑到像素的保证跨两个仓库 | AG2 量过的“编辑到像素 1 帧、呈现不加帧”由播放器与设计器一起做到 | 槽的一致性测试在 omui，产品在自己的 CI 里跑它；列车升级时两边一起验 |
| 合入之前 `main` 是空的 | 单 PR 到发布水平才合入 | 默认分支设为 `design`，或合入之前不公开 |
| mui 改为私有后公开仓库引用不到内部记录 | 系统的规则与 D 编号 | 规则的公开版在 `meng-engine/.github`；各仓库留决策摘要 |
| PR 分支被改写 | 上层钉住的提交消失 | 不 rebase、不强推；lint 检查列车里的提交可达 |
| 上层的 CI 从源码构建下层 | 与现在的全量构建相当，没有变快 | 沿用 mcpp 的全局构建缓存 |
| Pages 地址变化 | 站点的基路径与预算 | 导出时改写，站点的检查在新地址上重跑 |
| CI 的总量变大 | 现在一次构建服务全部成员；拆开后 mlibs 在十个仓库的 CI 里各构建一次 | 只跑自己的测试；按下层的提交缓存构建结果；车道按需；矩阵在节点上按列车跑一次 |
| mui 改为私有之后的 CI 分钟与 Pages | 免费方案对私有仓库的限额；macOS 与 Windows 的分钟按倍数计 | 改私有之前系统级的矩阵与 Pages 移到各仓库（它们是公开的） |
| Windows 上的路径长度 | git 依赖检出在 mcpp 的目录下，路径比现在深 | SP7 的演练里有 Windows 一行 |
| 读整个仓库的规则与测试 | 红 135 出过一次：拆分后的测试假定整个仓库在场 | SP4 的规则数据随仓库导出；SP7 的每一行都从零开始 |
| 构建工具在新的成员组合下出错 | omui 单独成为工作区后，示例 07 的测试程序与工作区以不同的选法构建同一个路径包，mcpp 重写它的 BMI，导入方校验不符（mcpp#1101，2026-12-18） | 按 D-210：成员与用例不变，该成员从工作区的一轮中排除、紧接着单独测，工作区外的包另用一份本地缓存（`tested_alone`、`--cache local`，模板的 `{{alone}}` 与 `split --test` 同一份；共用缓存时同样出错，演练 6）；上游修复后删去 |

## 10. 做法的次序（D-185）

- ① 从本体系出发：仓库图是数据（仓库表），导出是树与表的确定函数，在切换之前每一轮 CI 都执行，所以切换是一个已经验证过的状态，不是一次事件；整个系统是一组提交（列车），是一个可以复制与比较的值。
- ② 组合已有的能力：mcpp 的按键选包的 git 依赖、工作区继承与根的覆盖；已有的 `split` 车道与项目身份。
- ③ 业界的做法：单仓库加子树导出（只读镜像），多仓库加清单工具。本方案取多仓库为事实来源，因为各品牌要各自成立；清单工具由列车与逐行的改写器代替。

## 11. 未定的

1. 公开之后、切换之前，各仓库只有种子提交：README 的一行是否先换成 §4.3 的那一页（没有代码时只写一句话、标注与“代码在途”）。
2. `meng-engine/site` 的 Pages 地址与域名。
3. `mcpp.lock` 是否提交（现在不提交）：本文先用根的覆盖（`override = true`）钉住被范围请求的包。
4. mui 改为私有的时间（它私有之后系统级的矩阵也受分钟限额），以及公开的决策摘要写到什么粒度。
5. Meng Studio 的商标与域名的检索（§13 的品牌一行）。

## 12. 决策（2026-12-18 起按此实施）

| # | 决策 |
|---|---|
| D-291 | 项目拆到 `meng-engine` 组织下，每个品牌一个仓库；omui 是 meng 的 UI 框架 |
| D-292 | hanim 在 `Sunrisepeak/hanim`；包 `sunrisepeak.hanim.*`，模块 `hanim.*` |
| D-293 | mpal 暂在 `meng-engine/mpal`，包名 `mcpplibs.mpal` 不变 |
| D-294 | Live Design 分内核（mlibs）、运行时的最小底座（omui：槽、源的接口、增量求值、回放的播放，带槽的一致性测试）与产品 Meng Studio（仓库 `meng-engine/mstudio`，层 5：设计器与各场景的适配、目录、开发宿主、界面）；`omui dev` 按清单找提供者；`design.*` 的操作名不变 |
| D-295 | 依赖按 git 的提交，不发布到索引；成员行写下层仓库的 `git` 与 `rev`，由列车改写（D-311） |
| D-296 | 版本列车与仓库表是 mui 里的数据；成员行里的下层提交由工具改写 |
| D-297 | 新仓库不带历史；mui 原样保留并继续放内部资料与系统的入口，切换后代码不再改，以后改为私有 |
| D-298 | 每个仓库单 PR，经列车交叉验证；到可以发布的质量才合入与发布，自下而上；PR 分支不改写历史 |
| D-299 | 每个仓库的 README 不超过 100 行，次序按 §4.3（lint `readme`） |
| D-300 | devtools 按层分开：通用的进 mlibs 的工具包，各仓库的检查随仓库 |
| D-301 | 作品与系统基准在 `showcase`，官网与文档站在 `site`；只依赖 omui 的组件作品随 omui，仓库内部分框架、组件库、组件作品三块 |
| D-302 | 切换的条件是每个仓库的导出物在 mui 的 CI 里从零构建并通过测试；取代 D-232 的“过了发布门再拆” |
| D-303 | 第 11 条发布门按仓库写；仓库之间无环由 lint 按仓库表检查 |
| D-304 | 切换之前跨层的在制任务先收口；切换之后的任务在各自的仓库里做 |
| D-305 | 工具链的总入口：命令 `meng`，包 `meng.cli`，在 meng 仓库；运行时按清单发现 Meng Studio 与 gongfu 的入口（定下 D-278 留的名字） |
| D-306 | 对外的分发包与候选由 mui 的工作区按列车组装 |
| D-307 | 合入用合并提交，不压缩；一个仓库的 CI 只跑自己的成员的测试 |
| D-308 | 作品、官网与基准的包不带 `omui.` 前缀；跨仓库的规则数据由各仓库导出 |
| D-309 | 仓库已公开（2026-12-17）；目录布局按 §4.5：成员在 `modules/`，伞包在 `modules/<项目名>/`，项目的入口在 `tools/`，单包仓库的根就是包 |
| D-310 | 声明数据只有一种写法：人写的是 TS，程序写的是 JSON，同一份数据不提交两种；仓库的根只有一个身份文件 `<仓库>.project.xdef.ts`（§4.6） |
| D-311 | 依赖的来源：成员各自写，导出与列车逐行把下层仓库的 `path` 改写成 `git` 与 `rev`；每个来源只写一次的根表等 mcpp 在规划工作区之外解析路径包的继承条目再用（2026-12-18 修订，§6） |
| D-312 | 每个仓库一个薄程序 `<仓库>-devtools`，建在 `mlibs.devtools`（程序 `mlibs-devtools`）之上；mui 的发布门、台账、列车与导出是 `meng-system`（§5.1） |
| D-313 | 层在前端之上的提供者在运行时发现：包在清单里写 `[package.metadata.<前端>.contributes]`（角色与程序，或 `{name, program}`），前端从当前工程的依赖图（本包或工作区成员、所在的工作区、它们的 path 依赖，含 dev、build、feature 与平台块）找它，不加静态依赖；找不到就照常工作并说出怎样加上。T1 的 `mlibs.project`（`contributions`、`launch_of`：PATH 上的程序，否则在包目录里 `mcpp run`）；`omui dev`（`dev-player`、`dev-host`）、`omui build` 与 `omui-gen closure`（`designer`）、`meng`（`toolkit`：gongfu 的 studio、`meng studio`）都用它（SP8） |
| D-314 | 设计器的槽的一致性测试归槽的 owner：`omui.player.cts`（契约 `omui.player.designer@1`：`design.sources`、编辑到像素 ≤ 1 帧、提交、丢弃、拒绝带 `way`）与它的替身 `provide_stand_in()`；omui 自己的测试用替身，`mstudio.designer` 在自己的测试里跑同一套（SP8） |
| D-315 | omui 的命令行与 MCP 只带协议的目录；上层的工具把自己的动词目录交给它（`omui::cli::Verbs`：`mstudio agent`、`mstudio mcp`）；没有目录的动词由应用自述：按名字发出、应用答“没有这个操作”而它的 `describe` 列着这个动词时，改作 `invoke` 再发（`omui page design.edit` 因此不依赖 Meng Studio）（SP8） |
| D-316 | 开发播放器是 omui 的播放器入口加上链接的设计器（`mstudio-player`，入口不再有 `design` feature）；没有设计器的开发模式是热重载加 Agent 端点，不算问题；发布时带设计器的应用自己依赖 `mstudio.designer`（官网）（SP8） |
| D-317 | 目录归位（SP5）不在 mui 里移动目录：仓库表逐个文件给出落点，导出按 §4.5 写出每个仓库的布局；mui 的布局保持到切换（D-297 之后不再改），在 mui 里搬一次只增加改动面。`spec/` 在 mui 里仍是子模块；导出里按路径（并排检出）或按地址与子模块的提交（`git` 与 `rev`）取它（2026-12-18） |
| D-318 | 按地址取下层仓库的仓库，用 `<repo>-devtools lower` 把下层仓库按各自的提交检出到自己旁边（目录名取地址的最后一段，规范叫 `spec`），再往下逐层；lint 与数据注册表按 `git` 依赖在旁边的检出里找声明该包的成员（`mlibs::xdef::beside`），与 mcpp 在自己的克隆里找包的方式相同；仓库的 CI 在 lint 与测试之前执行它（SP9，2026-12-18） |
| D-319 | mui 是内部的开发仓库：各仓库收到的文件、提交与 PR 都不出现 mui 的名字、地址与工具名。指向只留在 mui 的文件的链接在导出时去掉、保留文字；系统的表改名为 `system.repos.xdef.ts`（定义模块 `mlibs/devtools`，它的拥有者 mlibs.devtools 的）；lint 与文档页按“表所在的仓库”识别系统自己的文件，不按名字；`cutover --restart` 从 main 重新开始各仓库的 `design` 分支一次，提交只写本轮做了什么和所取下层仓库的提交（2026-12-18） |
| D-320 | 组织主页（`meng-engine/.github`）的架构与分层图、完成情况图是 Meng Studio 设计的一个 omui 应用的视图：设计经设计器的动词完成并留下重放，数据（标注、收口清单）从仓库的事实生成，`meng-system org --push` 在每轮切换与每个节点之后更新（§14，2026-12-18） |
| D-326 | Agent 内核离开 mlibs，成为仓库 `meng-engine/magent`：包与模块采用系统的命名空间 `meng`（`meng.agent`、`meng.agent.control`、`meng.agent.cts`），第 0 层，依赖 mlibs；操作目录的生成器留在 mlibs，改名 `mlibs.ops`（`mlibs.devtools` 的 lint 读它，否则成环）；所有使用者在同一个提交里改完，不留别名（lint `legacy-import`）。目录格式、主体契约与六个原语作为增补提交给 openas（2026-12-20） |
| D-327 | 仓库的布局规范（§4.3）：核心在根（`src/`），具体模块在 `modules/`（每个写明理由），用户程序在 `apps/`，`tools/` 只放本仓库的开发工具；Agent 协议的接入是名为 `agent` 的 feature（2026-12-20） |
| D-328 | magent 与 mrender 的 design 分支以 squash 合入 main，不等 CI（2026-12-20，按维护者的决定，取代 §4.3 对这两个仓库“合并提交、到发布水平”的约定）；design 分支保留（其他仓库钉住的提交仍可达），main 随即合回 design，以后的 PR 只含新提交 |

## 13. 多视角自我 review（2026-12-17，AGENTS §6 的角度）

| 角度 | 发现 | 改动或去向 |
|---|---|---|
| 架构 | 设计器移到层 5 之后，xtools 的工作区组合（它的测试导入设计器）成了向上的边；对外的工具包要同时装 omui 的工具与产品的开发播放器，放在任何一个代码仓库里都要向上依赖 | 工作区组合随设计器走（§3.3）；分发包在 mui 的工作区按列车组装（§4.4，D-306） |
| 次序 | “`omui dev` 按清单找提供者”要贡献清单，而它是 RL7、RL8 的东西，还没做；第二版把设计器的搬出排在它前面 | 设计器的搬出从 SP2 移到 SP8，在 SP4 之后（§8） |
| 一致性 | 作品与基准的包叫 `omui.showcase.*`、`omui.bench`，官网叫 `omui.site`，而它们多数是引擎的作品；总入口的内部代号还在 | 改名一次改完，并入 SP2（D-308） |
| 稳定性 | 压缩合入会让上层钉住的提交离开 `main`；跨仓库的范围请求随索引浮动（当天实际发生） | 合并提交、不压缩（D-307）；根的覆盖钉确切版本（§6 第 6 条） |
| 质量 | 读整个仓库的规则（能力的 owner、xdef 的种类、成熟度）拆开后看不到别的仓库；“编辑到像素 1 帧”跨两个仓库 | 规则的数据随仓库导出（SP4）；槽的一致性测试由 omui 持有（§3.3） |
| 性能与资源 | 性能数字与体积不受仓库边界影响；CI 的总量变大（下层在每个上层的 CI 里重建） | 只跑自己的测试、按下层的提交缓存（§4.3）；记入风险 |
| 跨平台 | git 依赖的检出让 Windows 上的路径更深 | 演练里有 Windows 一行；布局把成员收在 `modules/` 一层之下，不比现在的 `modules/projects/<项目>/` 深 |
| 复用与收敛 | 没有新造机制：导出用已有的 `split`，发现用 RL7 的贡献清单，一致性测试用 `mlibs.cts`，覆盖与继承是 mcpp 的；新增的数据只有仓库表与列车 | — |
| 简洁 | 十一个仓库里 mpal（1 个包）、oweb（4 个）、gongfu（5 个）很小，每个仍要一套 lint、CI 与文档 | 同一个形状与共用工作流压低这份成本；不合并，因为各是一个品牌（前提 2） |
| 技术水平（D-185） | 切换是一个每轮都验证的状态而不是一次事件，系统是一组提交的值：这两点成立的前提是 SP7 的演练真的每个仓库一行 | SP7 的验证写明“每行从零构建并通过测试” |
| 品牌 | 名字的检索只有一次网页搜索；`mstudio` 有几个不相干的小项目 | §11 第 5 条 |
| 规则 | AGENTS 里有六处在切换那天不再成立：同一个 PR、根清单只有 `[workspace]`、成员之间只用 `path`、`mcpp.lock` 不提交、包的身份就是模块名（hanim 是例外）、`modules/` 的布局 | SP6 改 AGENTS；现在不改，方案通过 review 之后改 |
| 进度 | 0.1.0 的 60 个任务里 25 个在制；SP 再加 30–40 个检查点，其中 SP4 把 RL7–RL9 提前 | §8 的粗估；SP1 之后重估，并在 STATUS 里按任务号记 |
| 没有验证的 | 继承条目在规划工作区之外被拒绝（2026-12-18 实测，D-311 修订）；mui 改私有之后的限额按 GitHub 公开的说明写，没有量过 | SP3 与 SP7 各自先做小的一步 |
| 简洁（布局） | 成员直接放在根下时 omui 的根有 25 个以上的目录，mrender 20 个以上，README 被压到很下面 | 成员收进 `modules/`，根下不超过九个目录（§4.5）；mlibs 的路径因此一条不变 |

## 14. 组织主页：架构与进度图（2026-12-18 补充）

组织主页（`meng-engine/.github` 的 `profile/README.md`，GitHub 把它显示在组织首页）放两张图：系统的架构与分层，各仓库与模块的完成情况。两张图是整个项目的架构示意与工程进度，随完成情况定期更新；它们用 Meng Studio 制作，不手画。

### 14.1 做法的次序（D-185）

1. **原始性**：图是一个 omui 应用的视图，不是一张画。同一棵语义树出像素与 SVG，也给 Agent 读（`ui.snapshot`：每个仓库是一个带名字与数值的节点），所以“图上写的”与“Agent 读到的”是同一份事实。进度不由人填，由各仓库自己的事实读出：每个包的标注（稳定、预览、实验）、每个项目的收口清单（十项，`closure`），读法与 `docs/*/maturity.md`、`closure.md` 相同。
2. **组合**：制作就是 Meng Studio 的 Live Design：应用在开发播放器里运行（`mstudio-player --manifest system/org/design --dev`，设计器在窗口里），Agent 经 `mstudio agent` 发设计器的动词——`design.begin`，一步步 `design.edit`（每步在窗口里呈现改动的代码，下一帧见效），配色用 `design.variants`（几种配色各在替身里运行、并排成一块板，挑一个 `design.variants.pick`），`design.commit` 把成稿写回 `app/main.ts`；每一步是设计历史的一次提交，历史导出为重放（`design/architecture.replay.xdef.json`），可以放成一段设计过程的影片（`design.film`）。设计与数据分开：`app/main.ts` 是设计，`app/progress.ts` 是生成的数据；数据刷新不动设计。
3. **业界做法**（低线）：Mermaid、Graphviz 手写的依赖图与徽章。它们画不出“同一份事实给人与 Agent”，数据也要手改。

### 14.2 构成

| 部分 | 位置 | 是什么 |
|---|---|---|
| 设计 | `system/org/design/app/main.ts` | 两块画板：`architecture`（架构与分层）与 `progress`（完成情况），一个仓库一张卡片，节点都有显式 ID |
| 数据 | `system/org/design/app/progress.ts` | 生成：每个仓库的层、类别、一句话、主要模块、各标注的包数、收口清单的通过数与应通过数、数据的日期 |
| 设计过程 | `design/start.ts`、`design/architecture.replay.xdef.json` | `omui new` 的模板（起点）与 Live Design 会话的历史（11 步，2026-12-18） |
| 出图 | Meng Studio 的播放器与 `mstudio agent capture` | 应用在播放器里运行（无窗口时用 SDL 的 offscreen 驱动），经 Agent 端点按画板的节点导出 SVG（矢量，文字为轮廓，不依赖字体）；另一块画板由界面上的切换（`act … activate`）显示 |
| 更新 | `meng-system org [--push]` | 读事实写 `progress.ts`，在播放器里出两张 SVG 到 `system/org/profile/`；`--push` 把 `system/org`（文档、图与设计源）推到 `meng-engine/.github` 的 `main` |

### 14.3 布局与配色

- **架构与分层**（2026-12-18 第二稿）：标题“ME · Meng Engine”。按引擎自己的五层而不按仓库排（自上而下：作品；产品、框架与游戏核心层；UI；内核；基础），每一部分是一块：名字、它所依靠的那项技术（一行，类别色）、几个模块；`meng` 仓库分在游戏核心层（world、runtime、nav、playtest）与内核层（matter、dynamics、field、audio、video），`meng.ui` 是两者之间唯一的桥；Meng Studio 与 oweb 同层。部分之间“用到谁”画成向下的箭头，每条带一个词（designer、pages、built on、designs、renders、UI、simulation、pixels、motion、state）。右边一列是两个标准与每一部分给 Agent 的六个原语，最下面一条是“一棵语义树，多种渲染”。文字只留名字、技术与模块。
- **完成情况**：一个仓库一行，按层排列：包的标注堆叠条（稳定、预览、实验各占的比例与个数）、收口清单的十格（通过、欠、例外、不要求）、通过数与应通过数；页脚写数据的日期。
- **配色**：底色 `#faf9f6`、正文墨色 `#1e1b4b`（与官网同一套）；类别色：基础 `#475569`、框架 `#4f46e5`、引擎 `#c2410c`、产品 `#047857`，卡片用它的浅色底与同色边；标注色：稳定 `#15803d`、预览 `#2563eb`、实验 `#d97706`；欠的格子是空心灰 `#cbd5e1`。

### 14.4 更新与约束

- 每轮切换推送（`cutover --push`）之后与每个节点运行一次 `meng-system org --push`；图与提交里只写数据日期与各仓库的事实，不出现开发仓库的名字与地址（D-319）。
- 验收：重放的最后一步等于 `app/main.ts`，第一步是模板；两张 SVG 里每个仓库都有它的节点（`data-node`）；`progress.ts` 的数与 `closure.md`、`maturity.md` 一致（同一个读法）。
- 会话里发现的两处框架问题记入红灯：行里 `grow` 加 `basis: 0` 的子节点按宽 0 量折行文字，行的高度成倍放大（omui 布局；本设计改为显式宽度）；设计中的脚本所导入的模块被重新加载时，设计器尚未提交的编辑被丢掉，应用回到磁盘上的文件（Meng Studio 的播放器）。
- 决策 D-320：组织主页的两张图是 Meng Studio 设计的 omui 应用的视图，数据从仓库的事实生成，随切换与节点更新。
