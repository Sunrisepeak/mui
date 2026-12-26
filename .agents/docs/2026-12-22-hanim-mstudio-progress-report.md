# hanim 与 Meng Studio 终级方案的进度报告（2026-12-22）

状态：报告。范围：[hanim 与 Meng Studio 的终级方案](2026-12-21-hanim-mstudio-completion-design.md)（计划 H，切片 0–10，D-356–D-386）、并入其切片 7–9 的[世界方案](2026-12-21-meng-world-design.md)（WO1–WO16，D-387–D-397）、子方案[画布行为收敛到状态机内核](2026-12-22-canvas-behaviors-on-statechart-design.md)（CV1，D-398–D-401）。数据截至提交 `68f3277c0`（MR7）。任务的逐行证据在 [STATUS](STATUS.md) 与 [STATUS 归档](STATUS-archive.md)，本文只做汇总与对账。

## 0. 核心点

1. **任务完成 124 / 144（86%）。** 部分完成 7 项，未开始或停放 13 项。计划 H 的 119 项完成 100 项，世界方案 16 项全部完成，CV1 完成 8 / 9。
2. **切片 0–6 已闭合，切片 7–9 只剩尾项。** 切片 7 余 WB2、WB5 第 2 步、HX5、EG6、EV5；切片 8 余 CO1 第 2 步、CV1.9；切片 9（世界）已完成。切片 10（生态与收尾）未开始。
3. **一处实现的收敛基本完成。** 状态机（骨骼、画布行为、通用状态机）只有 `mlibs.statechart` 一处实现；表达式只有 `mlibs.expr` 一棵树；源文本的写回只有 `mlibs.ts:source`；WebSocket 与 HTTP 归 `mlibs.http`，哈希链归 `mlibs.hash`，FFT 经 mwrap 的 pocketfft。mwrap 的九个补充库已发布并进入索引。
4. **对标数据。** 已入台账的领先项：C6 Lottie 播放 1.45× ThorVG；状态机 1000 个开关 13.0× Rive 运行时；公式动画 14.73× Manim；GPU 百万控制点变形 8.1× CPU。持平项：节拍与起音检测对 librosa（1.11×、1.03×）。画布行为一次事件 p95 152 ns、零分配（预算 2 µs）；行为文件驱动的十万节点拖动与 C++ 实现持平。
5. **最近一轮矩阵（N15，run 50777945645）未全绿。** 已按根因修复四组（布局的叶节点捷径、MCP 工具数、平台页、公式设计器预算）与 Web 的监听用例；仍开：`showcase/quay/play` 的 `desktop_test` 在四个桌面行以信号结束（此前只记为 arm64）、`mlibs.text` 的 `math_test` 在 macOS 与 Windows 崩溃、宣传片的固定哈希、Web 上 mrender 的 `matte_test`、Windows 的 GPU 首帧 122 ms（界 100 ms）、macOS 的 GPU 变形基准少一个形状（1999 / 2000）。其中前两项与后两项未写入红灯清单，本报告补记（§6.2）。
6. **主要缺口。** 三维骨骼（HA8，验收 9）、Web 版工作台（WB2 与 ML7，验收 18）、外部服务档（PL1，验收 23）、插件目录（PL4）、并排评估（EV1、EV4、EV5、EV6，验收 27）、三维视口帧间隔 p99 9.87 ms（界 8.3 ms，红灯 198）。

## 1. 口径

- **任务数。** 计划 H §5 的任务表 119 项（EG 8、HA 9、HX 7、MR 7（含 HX3 发现的 MR7）、ML 20、SD 3、MW 9、OM 8、MK 8、ED 10、DS 5、WB 5、CO 3、PL 4（PL5 由世界方案取代，不计）、AS 5、EV 8），世界方案 16 项，CV1 9 项，共 144 项。
- **完成。** 计划写明的“完成的证据”已有，STATUS 记为 done；分步任务只在全部步骤完成后计为完成。EG2 以替代跑法通过（Chrome 159 的 wasm 分层编译崩溃，浏览器步骤用 `--liftoff-only`，待浏览器钉到 ≥ 161），计为完成并保留其重启条件。
- **工作量。** 自 `06ef493da`（2026-12-20，计划 H 之前）到 `68f3277c0`：198 个提交（177 个非合并），1845 个文件，+172,962 / −5,876 行；节点 N9–N15 七次。
- **验证。** 检查点以本机证据为准（Linux x64、lavapipe 与 RTX 4080、本机能构建的 Web）；矩阵只在节点发起（D-248）。

## 2. 按切片的完成情况

| 切片 | 任务 | 完成 | 未完成 | 结束时达到的能力 |
|---|---|---|---|---|
| 0 收口 | EG1–3、EG7、EG8；MW1、MW5、MW6、MR5；OM2 | 9 / 10 | EG7（等 okrun ≥ 0.8.3） | lint `owner` 收下已知重复与 `OWNER-OK:`；曲线编辑器；轨道遮罩 |
| 1 交互 | ML12、HA1–3、ML1、OM7、OM3、HX6、DS2、EV8；MW2、MW3、MW9、ML18、ML10；OM5、OM6 | 17 / 17 | — | 一台状态机在通用编辑器与状态机设计器里被人与 Agent 编辑，任意时刻寻址 |
| 2 制作 | ED1、ED2、DS1、ED3、ED7、ED10；ML9、ML11、ML4、MR2、MR6、ML17；OM1、HA5 | 14 / 14 | — | 曲线、关键帧、直接操作、控制台、动画设计器；每个手势一次写入，撤销后逐字节相同 |
| 3 互操作 | HX1–4、MK1、AS1–3；MW4、MW7、MW8、ML8、MR3、ML2、ML16、MR4；OM4、HA7 | 17 / 18 | OM4（预览，帧间隔 p99 红） | Lottie 与 SVG 进出；design@1 的差异、认领单元与资产；资产浏览器 |
| 4 二维 | HX7、ED9、MK2、EV2、SD2；ML3、MR1、ML14、ML13；HA4、HA8 | 9 / 11 | MR1（只有 CPU）、HA8（未开始） | 二维骨骼文档与遮罩；矢量工具；C6 领先 ThorVG 1.45× |
| 5 三维 | ED4、DS4、DS5、MK6、MK7、MK3；ML20、ML19、SD1、ML5；HA9、HA6、EV3、EV4 | 12 / 14 | DS5（2 / 4 步）、EV4（停放） | 三维视口与设计器经同一条 `place` 写入；授予带范围、期限、预算与审批人 |
| 6 公式、声音、会话 | DS3、EV7、AS4、MK4、MK5、ED5；ML6、ML7、ML15；PL1、OM8 | 8 / 11 | AS4（1 / 2 步）、ML7（部分）、PL1 | 公式设计器；对齐节拍；Noise 上的会话与签名请求；回放编辑与成片 |
| 7 工作台 | WB5、WB3、WB1、ED6、ED8、EG4、WB2；HX5、EG6；EV5、AS5 | 6 / 11 | WB5（1 / 2）、WB2、HX5、EG6、EV5 | 多窗口工作台、批注、运行模式、资产保留与回收；mstudio 按 D-327 布局 |
| 8 协作与分发 | CO1、CO2、CO3、MK8、PL3、PL2、WB4；EG5；CV1.1–CV1.9 | 15 / 17 | CO1（1 / 2）、CV1.9 | 邀请、加入、中继、在场；授予的编辑；事实簿的校验与导出；打包签名与安装；状态机只有一处实现 |
| 7–9 世界 | WO1–WO16 | 16 / 16 | — | 源与写回、结构表、组合、资产引用、座位与节奏、理由与内容标记、world@2、后果、行为、实验室即设计、粒子、信任、参与者契约 |
| 10 生态与收尾 | PL4、SD3、EV6；EV1 | 0 / 4 | 全部 | — |

另有 MR7（HX3 发现，不在切片表中）：已完成（§4）。切片表 143 项加 MR7 共 144 项。

## 3. 已完成的主要能力（按层）

### 3.1 基础层（mlibs、mwrap、标准）

- **状态机内核 `mlibs.statechart`**：层次状态、并行区域、枚举输入、内部转移、SCXML 次序的效果列表、批量写入、录制与逐位重放、推进零分配；条件可写成 `mlibs.expr` 文本，能降为比较项的降为比较项，其余编译成零分配的 `Program`（CV1.1–CV1.2，D-398）。
- **表达式 `mlibs.expr`**：一棵树、CEL 文本、打印与诊断；`Program` 按结构的字段编译、批量就地求值，各平台逐位相同（WO4）。
- **源文本 `mlibs.ts:source`**：JSON 与 TS 数据模块里每个值的写入位置；按指针替换、插入、删除、移动，其余文本逐字节不变；计算出的值拒绝并给两条出路（WO1）。
- **格式与媒体**：`mlibs.lottie`（规范 1.0.1 的模型，77 个文件往返）、`mlibs.svg`（resvg 静态子集 608 个文件，与 usvg 逐形状一致）、`mlibs.image` 的 GIF 与 APNG、`mlibs.signal`（起音、节拍、响度、WAV）、`mlibs.text.math`（KaTeX 表 95.9%，与 XeLaTeX 宽度平均差 0.0032 em，MathML Core 往返）。
- **网络与安全**：`mlibs.http`（HTTP/1.1、WebSocket、TLS、Autobahn 子集）、`mlibs.crypto`（Ed25519、XChaCha20-Poly1305、Noise XX）、`mlibs.hash` 的哈希链。
- **数据**：`mlibs.schema`（结构表与生成）、`mlibs.xdef.compose`（按 id 组合、覆盖、变体、来源）、`mlibs.delivery` 的资产块、解析器契约与打包。
- **标准**：openas 0.2.3–0.2.8（地址范围、期限、预算、审批人、理由、内容标记），openmui 0.5.3–0.5.4（`path` 属性类型、`contain`）。mwrap 2026.12.21.2 发布九个补充库并进入索引。

### 3.2 引擎层（mrender、hanim）

- **mrender**：变形目标的 CPU 绘制（MR1 第 1 步）、`mrender.overlay`（网格、轮廓、恒定尺寸手柄，CPU 与两种 GPU 逐字节相同）、子帧累积的运动模糊（MR3）、轨道遮罩、网格绘制无裂缝；MR7 的径向渐变焦点与 pad 规则（§4）。
- **hanim**：`hanim.machine` 与绑定、弧线转动、快门式运动模糊（与解析解差 0.38 级）、修剪路径与重复器、标记轨道与节拍对齐、二维骨骼与遮罩（`rig@1`）、公式的推导与播放、Lottie 与 SVG 的导入、Lottie 导出、APNG/WebP/GIF 导出、GPU 批量变形。

### 3.3 框架层（omui、magent）

- **omui 部件**：`omui.ui.graph`（图编辑器）、曲线编辑器、操纵器、命令面板与键位、`omui.ui.viewport`（GPU 绘制，预览）、多窗口宿主（Linux X11）、尺寸包含（`contain`）。
- **magent（`meng.agent`）**：design@1 的差异、认领单元、资产、三向合并、`space` 与 `world` 两个刻面与 `place`；远程会话（Noise over WebSocket、订阅、续连、离线合并、交接）；身份、邀请、撤销、签名请求；事实簿的哈希链与签名链头；授予的地址范围、期限、预算与审批人；批注；保留策略；座位、节奏与输入；`role@1`；信任；参与者契约。
- **画布行为（CV1）**：行为文件编译成状态机与动作表，在内核的 `Run` 上运行，扁平执行器删除；层次与并行；条件只读输入（D-399）；五个内置行为改为行为文件加原生部分（D-401）；节点的 `omui.behaviors` 属性给出活动状态，每次步进进入交互记录（`ui.timeline`、`ui.explain`），输入时间线重放（全程与停在手势中途）得到同一状态与场景。

### 3.4 产品层（Meng Studio）与世界（meng）

- **编辑器**：曲线、关键帧、直接操作、控制台、双语与读屏、三维视口、矢量工具、历史浏览器、回放编辑与成片、批注、运行模式、多窗口工作台。
- **设计器**：状态机、动画、公式、场景（三维）、骨骼（2 / 4 步）五个插件，各自通过 `mstudio.plugin.cts`。
- **资产与分发**：导入分派到格式的拥有者、导入设置与按平台派生、资产刻面、保留与回收、`bundle@1` 签名打包与先过套件再安装。
- **协作与接入**：`mstudio open --share`、`join`、`relay`；授予与角色的编辑；事实簿的校验与导出；`mstudio connect` 写入 Claude Code、Cursor、Codex 的 MCP 配置。
- **世界**：world@2 与设计服务、一个主体 `world`（设计与游玩同址）、后果与谓词、行为（`defineSystem` 编译成批量程序，1000 个物体 0.64 ms 一步）、物质实验室即设计、粒子、试玩、Meng Studio 的世界编辑器。

## 4. 最近完成的工作：MR7（`68f3277c0`）

- **问题**（HX3 发现）：`mrender::Gradient` 的径向 `end` 文档写作焦点，实现按中心绘制；pad 在几个色标同处 0 时在起点之前铺最后一个。hanim.svg 因此拒绝 resvg 的 13 个文件，Lottie 的高光（`h`、`a`）无法表达。
- **做法**：焦点偏离中心的径向渐变是从焦点（半径 0）到端圆的两点锥形渐变，t 用无相消的形式（`b ≥ 0` 时 `(b + √(b² − ac)) / −c`，否则 `a / (√(b² − ac) − b)`）；焦点在圆上或圆外时沿中心方向移到 0.999 r（`focal_inside`）；pad 在起点之前铺第一个色标（`Shader::before`），CPU 的整行路径、逐像素路径与 GPU 着色器一致。
- **证据**：raster 40 例；渲染 CTS 新增 `focal` 与 `stops at 0`，lavapipe 最大差 1 / 0，RTX 4080 0 / 0；mrender.vector 85 例；hanim.svg 多收 resvg 的 8 个文件（512 / 608，全部在阈值内，5 个按设计不同的列出）；Lottie 的高光即焦点（lottie_test）。
- **归属**：lottie_test 原先内嵌 Lottie JSON，违反 `lottie-format` 的归属（lint `owner`），改为三个数据文件（`tests/data/lottie-keys/highlight-*.json`）；lint 0。

## 5. 验收 32 条的对账（计划 H §8）

| # | 验收 | 状态 | 依据或缺口 |
|---|---|---|---|
| 1 | 状态机 | 基本达成 | 一处实现、逐位重放、任意时刻寻址；画布行为六条中第 6 条的设计器部分待 CV1.9 |
| 2 | 绑定 | 达成 | OM7：安全点上屏，双向往返 |
| 3 | 弧线转动 | 达成 | HA3 |
| 4 | 运动模糊 | 达成 | HA4（0.38 级）、MR3（GPU 与 CPU 相同） |
| 5 | Lottie 读写 | 达成 | ML10 77 个文件往返；HX1 370 帧中 345 帧在 ThorVG 的阈值内，入台账 |
| 6 | Lottie 导出 | 达成 | HX2：ThorVG 播放导出文件 5 个时刻 0% 差 |
| 7 | SVG 与动图 | 达成 | ML11、HX3（MR7 后 512 / 608）、HX4 |
| 8 | 二维骨骼 | 达成 | HA7、HX7 |
| 9 | 三维骨骼 | 未开始 | HA8 |
| 10 | 公式 | 达成 | ML3 95.9%；278 个公式宽度最大 0.027 em；ML20 往返；HA9 |
| 11 | 变形目标 | 部分 | MR1 只有 CPU；GPU 路径与 Khronos 样例待做 |
| 12 | 部件与编辑器 | 基本达成 | 用例、图像、键盘、读屏、撤销已有；屏幕 2 上各交互态的图像未成套 |
| 13 | 直接操作 | 达成 | ED3 |
| 14 | 三维视口 | 部分 | 一次操作与点选已有；帧间隔 p99 9.87 ms（红灯 198） |
| 15 | 设计器 | 基本达成 | 五个设计器通过套件；骨骼设计器 2 / 4 步；Agent 在开发模式改视图的验收按设计器补齐 |
| 16 | 回放编辑 | 达成 | ED5：27 / 27 帧与页面相同 |
| 17 | 多窗口 | 部分 | Linux X11 实测；Wayland、macOS、Windows 未验证 |
| 18 | Web 版 | 未开始 | WB2、ML7 |
| 19 | 远程协作 | 部分 | 无头、中继、续连、离线合并已有；Web 经 `wss` 加入与时延台账待 CO1 第 2 步 |
| 20 | 认证与授予 | 达成 | MK4、MK6、MK7 |
| 21 | 哈希链 | 达成 | MK5、ML14、CO3 |
| 22 | 结构化合并 | 达成 | MK2 |
| 23 | 外部服务档 | 未开始 | PL1 |
| 24 | 连接器 | 基本达成 | PL2；`claude -p` 只凭写入的配置 4 轮找到 design_* 工具；冷启动任务的成功率未入台账 |
| 25 | 打包与分发 | 达成 | WB4、AS2、AS5 |
| 26 | 布局 | 达成 | ML5（首次布局每节点 1.75 次）、OM8、WB5 第 1 步 |
| 27 | 证据 | 部分 | EV2、EV3、EV7、EV8 入台账；EV1、EV4、EV5、EV6 未做 |
| 28 | 一处实现与第三方 | 基本达成 | 状态机、表达式、写回、WebSocket、HTTP、哈希链、FFT 各一处，表里没有 `until`；九个库发布；全组织的 lint 待节点时各仓库复核 |
| 29 | 工程 | 部分 | lint 0、D-327 布局；十二个仓库的 CI 未全绿（§6） |
| 30 | 双视角 | 部分 | 各新能力有目录任务；有界面的真实窗口验收未成套 |
| 31 | 预算 | 部分 | 新包的基准预算多数已有；体积增量与 D-247 十二项的复核待节点 |
| 32 | 平台表 | 部分 | 新能力的格子未全部填写 |

达成 15 条，基本达成 5 条（1、12、15、24、28），部分 9 条（11、14、17、19、27、29–32），未开始 3 条（9、18、23）。

## 6. CI 与红灯

### 6.1 N15 矩阵（run 50777945645，2026-12-21）

| 行 | 结论 | 失败的测试程序 |
|---|---|---|
| lint、Android、mpal、hanim、meng、site、mlibs、gongfu、mrender、magent 的独立导出 | 通过 | — |
| Linux x64、Linux arm64 | 失败（各 9 / 211 个成员） | `cli_test`、`formula_designer_test`、`desktop_test`（信号 139）、`markdown_view_test`、`promo_test`、`template_test`、`stream_test`、`platforms_test`、`viewer_test`、`wall_test` |
| macOS | 失败（11 / 211） | 同上，另有 `math_test`（信号 139）、`morph_gpu_bench_test` |
| Windows | 失败（11 / 211） | 同上（`desktop_test` 退出 133），另有 `math_test`（253）、`host_test` |
| Web | 失败（3 / 79） | `http_test`、`websocket_test`、`tls_test`、`server_test`、`remote_test`、`matte_test` |
| omui、oweb、mstudio、showcase 的独立导出 | 失败 | 与桌面行的同名测试相同 |

### 6.2 处理情况

| 根因 | 涉及 | 状态 |
|---|---|---|
| `mlibs.layout` 的叶节点捷径使已测量节点的子节点未放置 | markdown、viewer、stream、wall、oweb 模板、mstudio | 已修（1cf31fca5），待下一轮矩阵确认 |
| MCP 工具数（75）、平台页、公式设计器的预算（自身形变的相位搜索 18.7 → 9.4 ms） | `cli_test`、`platforms_test`、`formula_designer_test` | 已修，待确认 |
| Web 上监听类用例（openkal-emscripten 0.16.1，index #1127） | http、websocket、tls、server、remote | 已修，用例声明 `loopback listening` |
| 宣传片的固定哈希 | `promo_test`，四个桌面行 | 开 |
| `showcase/quay/play` 的窗口用例以信号结束 | `desktop_test`，Linux x64、arm64、macOS（139），Windows（133） | 开；此前只记为 arm64，实为四个桌面行 |
| `mlibs.text` 的数学用例启动即崩溃 | `math_test`，macOS（139）、Windows（253） | 开；未记入红灯清单 |
| GPU 窗口首帧 122.2 ms（界 100 ms） | `host_test`，Windows | 开；未记入红灯清单 |
| 百万控制点变形少一个形状（1999 / 2000） | `morph_gpu_bench_test`，macOS | 开；未记入红灯清单 |
| mrender 的遮罩用例 | `matte_test`，Web | 开 |

STATUS 红灯清单另有 21 行未关（2、9、33、50、56、67、87、102、145、148、152–156、158、160、164、166、171、177–181、190、194–198），其中 194–196 待对应平台确认。

## 7. 计数

| 计数 | 值 |
|---|---|
| 任务 | 完成 124、部分 7、未开始或停放 13（共 144） |
| lint | 0（`68f3277c0`） |
| STATUS | 200 行（上限 200） |
| 声明台账 | 无证据的声明 0；本计划入账 C6、switch-1000、formula、morph-1m、节拍与起音等 |
| 新包 | `omui.ui.graph`、`mlibs.http`、`mlibs.svg`、`mrender.overlay`、`omui.ui.viewport`、`mlibs.crypto`、`mstudio.vector`、`mlibs.text.fonts.stix` 等，各自写明成立的理由 |
| 子 Agent | 2026-12-21 晚起不再使用；线 A、线 B 的停放工作由主会话承接 |

## 8. 未完成项（按 D-219 的三类）

### 8.1 确定可做、未做

| 任务 | 内容 | 等什么 |
|---|---|---|
| CV1.9 | 状态机设计器打开行为文件；Agent 经它修改，下一次事件按新文件运行 | 无。需要：omui 的 `behavior` 主体（`check`、`set`、`insert`、`remove`、`move`，写回经 `mlibs.ts:source`），已挂载画布在文件变化后换用新 chart（同名状态保留），设计器按种类选择主体 |
| MR1 第 2 步 | 变形目标的 GPU 路径；Khronos 样例 | 无 |
| WB5 第 2 步 | 工作台场景在真实显示器上的帧 CPU p99 入台账 | 屏幕 2 的一次安静测量 |
| DS5 第 3–4 步 | 骨骼设计器的笔画、约束与片段，三维 | 第 4 步等 HA8 |
| HX5 | 页面运行时包（`hx5-split-wip` 上 hanim.document 的拆分已写、未构建） | 无 |
| EV4 | 三维确定性与寻址耗时对照 three.js 与 Blender（`line-b-ev4-wip`） | 无 |
| EG6 | 外部消费者探针由已发布的包构建 | 无 |
| SD3 | `plugin@1`、`workbench@1`、`asset@1` 的界面相关增补 | PL4 |
| PL4 | 插件目录；五个以上示例插件 | 无（WB4 已完成） |
| EV5、EV6、EV1 | 编辑到上屏与多 Agent 时延的对照；演出的具名并排与宣传片同路；冷启动的跨产品并排 | EV1 的口径按 D-369；测不了的写明口径 |
| N15 的开放红灯 | §6.2 的五项 | 按根因修复，下一轮矩阵确认 |

### 8.2 需要设计或有风险

| 任务 | 问题 |
|---|---|
| HA8 | 三维骨骼（混合空间、惯性过渡、IK、落脚锁定、动作匹配）是 L 级任务，验收 9 与 DS5 的三维部分依赖它 |
| WB2、ML7 | Web 版工作台依赖 os 在 Web 上的持久存储（OPFS 写在后面、启动载入）；上游 PR 流程 |
| PL1 | 外部服务档的宿主：崩溃隔离、用量上限、受限启动，各平台的限制能力不同 |
| CO1 第 2 步 | 参与者的窗口、离线分支合并的界面、Web 经 `wss` 加入（依赖 WB2） |
| AS4 第 2 步 | 视频的解码归 meng，mstudio 不可依赖 meng：需要决定解码器的拥有者或接口位置 |
| OM4 / 红灯 198 | 视口帧间隔 p99 9.87 ms，原因待在安静负载下与宿主的呈现、垂直同步一起追踪 |
| EG7 | 上游 okrun ≥ 0.8.3 |

## 9. 下一步（顺序与依赖）

```
CV1.9 ─► N15 开放红灯（按根因）─► 切片 7–8 的尾项
                                              ├─ HX5、EG6、EV4（停放工作收口）
                                              ├─ MR1 第 2 步、WB5 第 2 步
                                              └─ HA8 ─► DS5 第 3–4 步
ML7 ─► WB2 ─► CO1 第 2 步
PL1 ─► PL4 ─► SD3
EV1、EV5、EV6 ─► 切片 10 的矩阵与 32 条验收的最终对账 ─► 自我 review
```

- **CV1.9 先于其余尾项**：它闭合状态机这一条验收，改动集中在 omui 的画布组件与 mstudio 的状态机设计器，不触及其他线。
- **红灯在节点前按根因修复**：`desktop_test` 与 `math_test` 的崩溃在本机复现或以平台特有的原因定位；首帧与变形基准的失败先确定是性能界还是正确性问题，不改期望值、不放宽阈值。
- **矩阵只在节点发起**：下一次在切片 7–8 的尾项完成后，以两轮为限（D-248）。
