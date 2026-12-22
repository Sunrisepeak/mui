# hanim 与 Meng Studio：完成情况与对比分析（2026-12-21）

状态：报告（内部，不随任何仓库导出）。数据截至 2026-12-21：本仓库的数据来自测试、声明台账（`docs/release.claims.xdef.json`）、领先台账（`evaluation/lead.ledger.xdef.jsonl`）与验收台账（`evaluation/acceptance.eval.xdef.jsonl`）；竞品的数据来自 2026 年 12 月的公开资料，以第三方汇总为主，未经同机实测的不作为本体系的证据（D-135）。由此得出的实施方案见 [终级方案](2026-12-21-hanim-mstudio-completion-design.md)。

## 0. 结论

1. AG10 的任务（[编辑器底座方案](2026-12-20-mstudio-editor-foundation-plugins-design.md) §24、§25）全部完成，本机验证通过；§20 的验收中 1–7、11–16、19、20 有测试与台账，17、18 在声明台账。
2. 成熟度：hanim 的核心是稳定级，公式、数学图形与三维为实验级；Meng Studio 整体为预览级，插件框架与资产为实验级。
3. 领先之处集中在架构性质：任意时刻跨编译器与 Web 逐位相同；文档与公式的每一项可寻址；像素可追溯到对象；人与 Agent 使用同一组操作与同一份历史；编辑器经统一的设计服务协议接入领域。主流与新势力的产品都未完整提供这些性质。
4. 落后之处集中在产品广度：编辑器的功能深度、Web 版、远程协作、插件与格式生态、外部使用者。
5. 竞争压力主要来自新势力。Rive 在 2026 年转向“Agent 原生”（编辑器内置 Agent、外部 Agent 经 CLI 编辑文件并在历史中署名、Agent 操作预览）；Figma 在多人画布上加入可并行的多个 Agent。“Agent 原生”这一标签正在被占用，本体系的区分须落在确定性、可寻址、可溯源与协议化，并以并排实测为据。

## 1. 完成情况

### 1.1 hanim

| 能力 | 标注 | 证据与数据 | 缺口 |
|---|---|---|---|
| 值、曲线、通道、程序、引擎、时间线 | 稳定 | GCC、LLVM、Wasm 上任意时刻的求值逐位相同（`golden_test`） | — |
| 四十个配方 | 稳定 | 每个按全程采样验证（端点、中间态、打断、反向） | — |
| 跨表示形变（属性、轮廓、显示列表、字形） | 稳定 | `path_morph_test` | 两幅图之间沿弧线的转动 |
| 弹簧与软体 | 稳定 | `drive_test`、`deform_test` | — |
| Agent 面：主体 `document`、`timeline`，`design@1` 的 H1–H3 | 预览 | hanim.studio 97 个用例；不装技能的 Agent 冷启动“边下落边淡入”3/3（17–23 条命令，103–118 s） | — |
| 公式：LaTeX 子集，排版按 TeXbook 附录 G 与 OpenType MATH | 实验 | 16 个公式的语料与 XeTeX 并排：宽度平均差 0.034 em（最大 0.310），高度 0.033（0.186），深度 0.027（0.191）；与 KaTeX 的高度与深度 0.044（0.189）；两次排版逐字节相同 | 支持的命令少于 KaTeX；最大偏差 0.31 em |
| 公式动画 | 实验 | `x² + 1 → x³ + 1` 在 854 × 480、单线程上每帧 0.114 ms，Manim（Cairo，`TransformMatchingTex`）0.948 ms；底数不动，只有指数变化 | 专门的公式设计器 |
| 数学图形：坐标轴、数轴、平面网格、函数图像、参数曲线、向量场 | 实验 | 各对象的离屏图像 | — |
| 三维：slerp 与 squad、旋转值、三维路径、相机配方、桥 `hanim.scene` | 实验 | 跳到同一时刻两次像素哈希相同；像素追溯到对象与通道 | mrender 不绘制变形目标；没有三维视口 |
| 骨骼（三维，glTF 与 ACL） | 预览 | 作品 quay 在用 | 混合空间、惯性过渡、IK、动作匹配只有接口；没有二维骨骼与网格变形 |
| GPU 批量求值 | 预览 | lavapipe 上的用例 | 真实 GPU 上的数据缺（台账 2026-11-08 记为未验证） |
| 同一段动画的播放性能对照 ThorVG（C6） | 稳定 | 台账最后一条（2026-11-17，CI 机器）0.79 倍、本机（2026-11-15）0.86 倍；2026-11-27 的光栅改进后本机 0.879 ms 对 0.925 ms，未入台账 | 台账待补；README 仍写落后 |
| Lottie 文件的读写 | — | 没有：C6 的基准由 hanim 自己的对象构造同一段动画，只为 ThorVG 与 rlottie 写出 Lottie 文件 | 导入与导出都缺 |

### 1.2 Meng Studio

| 范围 | 已完成 | 标注 |
|---|---|---|
| SP8 的部分 | 应用即设计器：Agent 发 TS 或 `design.*`，回答后的下一帧上屏；git 式历史；替身里的预览与变体板；历史成片；C++ 应用的开发宿主 | 设计器预览，开发宿主稳定 |
| 协议与规范 | `meng.agent.design@1`（六个侧面与套件）；`plugin@1`、`workbench@1`、`policy@1` | 预览 |
| 插件宿主与工作台 | 内置与脚本两档；单窗口工作台：画布首页、区域与停靠、切换编辑器类型、卡片与区域互通 | 预览 |
| 通用编辑器 | 大纲、属性、预览（点像素选中）、时间线、操作、源码、历史与结构差异、参与者、活动与审计 | 预览 |
| 并发与授权 | 属性级排序；各自撤销；手势认领、人优先、`retry_after`；四个档位与全停；每次判定一条带依据的事实 | 预览 |
| 插件框架 | `mstudio plugin new`、`dev`、`check` 与 `mstudio.plugin.cts`；时间线设计器由 Agent 在开发模式里实时做出 | 实验 |
| 资产 | `asset@1`、内容寻址存储、图片与字体的可重放导入、资产浏览器 | 实验 |

实测（RTX 4080，`HDMI-0`，120 Hz）：三个 Agent 同时工作时 119.9 fps，2396 次刷新无一错过，帧 CPU p99 6.33 ms；时间线设计器在真实窗口中帧 CPU p99 4.32 ms；人拖动时两个 Agent 的应答时延 p99 16.6 ms；冷启动 3/3。

未做（原方案 §19 列为 0.2）：多窗口与分离窗口；外部服务档与 Lottie 导入；差异与合并、空间、认领单位、资产四个侧面；按领域的结构化合并；曲线编辑与三维视口；动画、公式、三维、骨骼的设计器；远程协作与认证、事实簿的哈希链；授权的地址范围与期限、代为审批的执行者；Agent 的连接器与角色数据包；Web 版；打包与分发；向 openmui 提增补；mstudio 按 §17 收敛。§24.7 的后续：尺寸包含（规范属性）、首次布局每节点约 8 次、按项目声明的领域激活插件。

文档与实现的不一致：mstudio 的 README 与 STATUS 仍写“工作台还没有做”，README.zh 未列 `mstudio.editors`、`mstudio.plugin.cts`、`mstudio.assets`；hanim 的 STATUS 中 AG10 一行仍写“下一步 H3”，冷启动的发现一行仍写“未修”（§24.7 已修）；hanim 的 README 的标志性特性表未含公式与三维。

## 2. hanim 与动画工具的对照

参照：主流为 After Effects 与 Lottie、Manim、GSAP、Spine、Unity Timeline 与 Unreal Sequencer；新势力为 Rive（编辑器 Agent、AnimaScript、CLI 1.15、状态机与数据绑定）、Remotion（v4，12 个官方 Agent 技能）、HyperFrames（以 HTML 写视频，Apache-2.0）、Revideo 0.11（Motion Canvas 的分支；Motion Canvas 自 2024 年 12 月未发版）、面向 Manim 的 Agent 技能与生成器、生成式视频模型。

| 维度 | 参照的最强者 | hanim | 结论 |
|---|---|---|---|
| 确定性：任意时刻、跨平台逐位相同 | Manim、Remotion 按帧确定渲染，不保证跨编译器与 Web 逐位相同 | 有，测试守住 | 领先 |
| Agent 的修改粒度 | Manim 技能与 Remotion 生成代码；Rive CLI 编辑文件 | 按地址的结构化操作，拒绝带出路，像素可溯源 | 机制领先，未做同任务并排 |
| 公式与公式动画 | Manim（`TransformMatchingTex` 需人工分组） | 按结构匹配，每帧快 13.3 倍 | 性能领先；覆盖面与生态落后 |
| 交互动画：状态机与数据绑定 | Rive | 可打断的交互通道与统一仲裁；骨骼有内置的状态机；没有通用的状态机文档与绑定 | 落后 |
| Web 上的动画驱动 | GSAP | 1000 个对象的驱动平均快 4.7–5.0 倍 | 领先 |
| 同一段动画的播放 | ThorVG | 台账落后，新数据领先 5%，待入台账 | 待确认 |
| Lottie 互操作 | Lottie 生态 | 不能读写 Lottie 文件 | 缺失 |
| 三维动画 | Unreal Sequencer、Blender | 确定性与溯源；广度与工具缺，不画变形目标 | 广度落后，独有性质未并排 |
| 二维骨骼 | Spine | 没有 | 缺失 |
| 运动模糊、遮罩与蒙版、逐字形的文字动画 | After Effects、Rive | 运动模糊没有；其余待核对 | 落后或待核对 |
| 制作工具 | After Effects、Rive、Cavalry、Jitter | 通用编辑器与时间线设计器（预览） | 落后 |
| 运行时的分发 | Rive（Web、iOS、Android、Flutter、Unity、Unreal 的运行时） | C++ 模块与 Wasm，四个一级平台；没有面向 Web 的独立运行时包 | 落后 |
| 与生成式视频 | Sora、Veo、Kling 一类 | 产出可编辑、可寻址、确定的动画程序，而非像素 | 定位不同 |

## 3. Meng Studio 与编辑器、设计工具的对照

参照：主流为 Unity 与 Unreal 的编辑器（AI 助手，MCP 或 CLI）、Godot（社区 MCP）、Blender、Figma、VS Code 与语言服务器协议（架构类比）；新势力为 Rive 编辑器的 Agent、Figma 的画布 Agent（2026 年 5 月 beta，多 Agent 并行）、Roblox Studio（内置 MCP，执行前给出可审的计划，试玩 Agent）、Unity 的助手（Ask、Plan、Agent 三种模式）。

| 维度 | 参照 | Meng Studio | 结论 |
|---|---|---|---|
| 领域接入 | 反射与序列化（Unity、Unreal）、进程内反射（Blender） | 设计服务协议，进程内外皆可；同一编辑器不改代码编辑 hanim 文档与界面文档 | 架构领先 |
| 人与 Agent 对等 | Agent 调 API 或写脚本，与人的路径不同 | 同一组操作、同一种观察、同一份历史；单一写路径 | 领先 |
| 多 Agent 并发 | Figma：服务器排序，属性级，远程 | 一个权威、属性级、认领、各自撤销、人优先；三个 Agent 下 120 fps | 机制持平或领先；只限本机 |
| 授权与审计 | Roblox、Unity：执行前一次审阅 | 四档与全停；判定即事实；Agent 不能自行提档 | 机制领先；缺远程认证与哈希链 |
| 历史 | Figma 的版本历史；Rive 记录改动的 Agent | 分支、合并、回退；所有插件同一份历史；回放成片 | 领先 |
| 编辑到上屏 | 无公开的帧级指标 | 回答后的下一帧，测试守住 | 指标领先，未并排 |
| Agent 的观察 | 截图加模拟输入（Roblox）；操作预览（Rive） | 语义树加像素溯源 | 领先 |
| Agent 冷启动 | 需先装 MCP 与技能 | 只凭端点完成任务，3/3 | 领先，未并排 |
| 编辑器的功能深度 | 曲线编辑、三维视口、多窗口、直接操作与吸附、完整的资产管线 | 单窗口、通用编辑器、图片与字体的资产 | 落后 |
| 平台 | Figma 以浏览器为先；Rive 有 Web 版 | 桌面四个一级平台；Web 只保证构建 | 落后 |
| 插件生态 | VS Code、Unity、Blender 的生态 | 框架、模板、套件齐备，没有第三方插件 | 落后 |
| Agent 当场做出编辑器插件 | 无 | 时间线设计器即如此做出 | 独有 |

## 4. 分角度

- **架构。** 两条线按单一归属落位：编辑归设计服务协议，渲染归 mrender，布局缓存归 `mlibs.layout`，字体包归 `mlibs.text`；下层不依赖 mstudio，由 lint 守住。N8 一个节点的跨层接口改动为 18 次，偏多。
- **稳定性。** 节点前的独立 review 找出 8 个缺陷，均加用例修复；矩阵找到 3 个 Linux 上测不出的问题（macOS 的帧图层生命周期、Windows 的 260 字符、clang 的别名），第三轮确认 macOS 与 Linux 的修复。第三轮另有两个新红：Windows 上后台写盘的读取次序（`texts()` 先读盘后看待写，写入在两者之间落盘时读到旧文本；本机以校准的压力用例复现，3000 次中 4 次，修复后 0 次），Web 上 `omui.lang.js` 在页面中的用例在 CTS S 级 `form` 场景处停住至 300 s 超时（原因在查）。
- **用户体验。** 人：画布卡片、状态栏的档位与全停、Agent 的改动进入历史待审。Agent：拒绝带出路，冷启动 3/3。缺熟练用户的深度工具：曲线编辑、多窗口、快捷键与命令面板、直接操作。
- **兼容与升级。** 只有新增，文件格式未变，API 清单已写出，旧文档照常读取。
- **跨平台。** 四个一级平台中三行在第三轮为绿；Web 上集合包的总模块等待 mcpp#1111，各库以自己的模块导入。
- **测试覆盖。** hanim.studio 97 个用例、mstudio 42、mstudio.cli 19、meng.agent 52；协议与插件各有套件。
- **体积。** CI 以 LLVM 检查，在预算内；本机 GCC 构建超出预算（红灯 197），增长不来自 W1。

## 5. 结论到方案

缺口按归属分到 hanim、mstudio 与其下的基础库，全部列入 [终级方案](2026-12-21-hanim-mstudio-completion-design.md)，不设延期；方案同时补齐 §2、§3 中“未并排”的各项实测。

## 6. 复核：每一格与台账的行（2026-12-23）

§2、§3 写于方案之前；本节按同样的行给出现在的结论，每一行指向台账或用例（验收 27）。台账：`lead` 是 [lead.md](evaluation/lead.md)，`acceptance`、`film`、`exact`、`coldstart` 是 `evaluation/` 下的同名文件。

### 6.1 hanim

| 维度 | 现在的结论 | 台账的行 |
|---|---|---|
| 确定性 | 领先：同一输入时间线在本机与 Web 上逐位相同，可寻址到任意更早的时刻 | `lead` hanim.one-engine（2026-12-21） |
| Agent 的修改粒度 | 机制领先；同一任务的结果不全领先：三个短动画各九次，四家都完成，用时最短，新增 token 多于 Manim | `acceptance` EV1；`film` moves |
| 公式与公式动画 | 领先：一帧快 13.7–14.7 倍，排版与 XeLaTeX 的平均差 0.0003 em，KaTeX 的支持表覆盖 95.9% | `lead` playback.formula-morph、playback.formula-segments；声明 text.formula-layout |
| 状态机与数据绑定 | 领先：一千台状态机一帧的驱动快 13 倍 | `lead` machine.switch-1000.web |
| Web 上的动画驱动 | 领先：4.7–5.0 倍 | `lead` motion.drive-1000.web |
| 同一段动画的播放 | 领先：1.30–1.45 倍 | `lead` playback.lottie-200 |
| Lottie 互操作 | 读写都有。没有拒绝项的 43 个文件里，215 帧中 202 帧与 ThorVG 一致，210 帧与 ThorVG 或 Skottie 一致；特效大多不支持，逐项拒绝 | `acceptance` HX1、HX2 |
| 三维动画 | 寻址领先 three.js 2.9 倍；广度仍落后 Unreal 与 Blender（没有布料、面部捕捉与资产市场） | `lead` scene3d.seek-64x121.web |
| 二维骨骼 | 有：骨骼、带权重的网格、约束、骨骼设计器；没有与 Spine 同机并排，不写结论 | hanim `body_test`、`deform_test`、`constraint_test` |
| 运动模糊、遮罩、逐字形的文字 | 都有；快速横移的圆离解析解更近（32 次取样 0.63，Blender Cycles 256 个样本 1.97） | `exact` streak |
| 影片的画面与动作 | 离精确覆盖最近；盲看的结论见报告 | `exact`；`film` reel；[2026-12-22-films](evaluation/reports/2026-12-22-films.md) |
| 制作工具 | 五个设计器与三维视口（预览）；作者生态落后 | 平台表 widgets.editing、workbench |
| 运行时的分发 | 页面的 npm 包已有，体积是 Rive 精简版的 1.8 倍；没有 iOS、Flutter、Unity 的运行时，落后 | `acceptance` HX5；`lead` machine.switch-1000.web.runtime_bytes |

### 6.2 Meng Studio

| 维度 | 现在的结论 | 台账的行 |
|---|---|---|
| 领域接入 | 架构领先：同一组编辑器不改代码，编辑 hanim 文档与界面文档 | `acceptance` 第 16、2 项 |
| 人与 Agent 对等 | 领先：同一操作、同一事实、同一逆操作 | `acceptance` 第 11、3 项 |
| 多 Agent 并发 | 三个 Agent 下 119.9 帧、无一错过；经网络的两个窗口 p50 61–63 ms（两端各 20 ms 的链路）。Figma 需要付费席位，未并排 | `acceptance` 第 5、14 项与 CO1 |
| 授权与审计 | 机制领先：四档、全停、签名的授予与哈希链；远程参与者同样受约束 | `acceptance` 第 12、13 项；`mlibs.crypto`、`meng.agent.remote` 的套件 |
| 历史 | 领先：分支、结构化合并、回放成片 | `acceptance` 第 1、7 项 |
| 编辑到上屏 | 领先：保存文件到上屏 p50 14.1 ms，Rive 的预览 243.9 ms | `acceptance` EV5 |
| Agent 的观察 | 领先：语义树加像素溯源 | `lead` omui 的 B |
| Agent 冷启动 | 不装技能完成任务的比例见该行 | `coldstart` workbench-desktop、-connector、-page |
| 编辑器的功能深度 | 曲线、节点图、时间线、三维视口、多窗口、直接操作已有；广度仍落后 Unity 与 Blender | 平台表 widgets.editing、multi-window |
| 平台 | 桌面之外有 Web 版，能编辑、保存、加入他人的工程 | 平台表 workbench、workbench.shared |
| 插件生态 | 框架、模板、签名的包与安装已有；没有第三方插件，落后 | 平台表 plugins.packaged |
| Agent 当场做出编辑器插件 | 未见同类 | `acceptance` 第 6、7、15 项 |

## 来源

- Rive：[Release Notes](https://releasebot.io/updates/rive)、[CLI 1.10.0](https://hireriveanimator.com/rive-cli-1-10/)、[Editor Changes (2026)](https://www.rivemasterclass.com/blog/what-changed-in-rive-editor)、[Features](https://rive.app/features)
- Manim 与 Agent：[manim-video](https://mcpservers.org/agent-skills/browser-use/manim-video)、[manim-animator](https://github.com/Hmzbo/manim-animator)、[AnimG](https://animg.app/en)
- 程序化视频：[Best Programmatic Video Tools in 2026](https://rendercomp.com/blog/best-programmatic-video-tools-2026/)、[Motion Canvas vs Remotion (2026)](https://www.fluos.io/blog/motion-canvas-vs-remotion)、[Remotion alternatives 2026](https://trymontage.ai/guide/remotion-alternatives)
- 游戏引擎与 Agent：[AI game engines in 2026](https://www.aigamer.gg/guides/ai-game-engines)、[Game engine agent tooling compared](https://indexagentica.com/compare/game-engine-agent-tooling/)、[MCP servers for game development 2026](https://sprixen.com/blog/best-mcp-servers-for-game-development-2026)
- Figma：[TechCrunch, 2026-05-20](https://techcrunch.com/2026/05/20/figma-adds-an-ai-assistant-to-its-collaborative-canvas/)、[iTWire](https://itwire.com/business-it-news/business-software/figma-introduces-an-agent-directly-on-its-multiplayer-canvas-optimized-for-design-workflows-and-connected-to-the-right-context)
