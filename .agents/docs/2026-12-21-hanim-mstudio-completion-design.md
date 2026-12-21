# hanim 与 Meng Studio 的终级方案：补齐全部缺口（D-356–D-386）

状态：第五版，待 review（2026-12-21）。第五版是第二轮自我 review 与实施拆分（§11.3、§12；D-384–D-386）：三条线重新分工，主会话的份额由 64% 降到 51%；大任务分步，跨线的交接点列表；mwrap 的九个库逐个合入、收尾时一次发布；补上四处设计的漏洞。本方案与对比报告只留在系统元仓库的 `.agents/docs`，不切出到公开仓库（§12.8）。第四版是多视角 review 的结果（§11：十二个视角、二十九项发现，全部并入正文；D-377–D-383）：改正分层与三处事实，补上 `mcpplibs.os` 的三项上游、浏览器参与协作所需的 TLS、信任与审计的细节、每项能力的三级次序，新增七项缺口，关键路径改为基础先行。第一版按归属分配缺口；第三版加入“使用的第三方库一律经 mwrap 以模块使用，缺的补充到 mwrap”（D-376，§3.3）：九个库补入集合包，自己实现的各写明理由。第二版加入“通用且体量足以独立的能力先作为 mlibs 的独立包、同一能力在组织的各仓库里只有一处实现”（D-357、D-371），据此把 Lottie、SVG、状态机、信号分析、加密与网络传输下沉到 mlibs，并按推荐定下第一版的七项待定（§9）。依据：[对比分析报告](2026-12-21-hanim-mstudio-comparison-report.md)；[编辑器底座方案](2026-12-20-mstudio-editor-foundation-plugins-design.md) §19 列为 0.2 的各项、§22.1 的顺延、§24.7 与 §25.5 的后续；hanim、Meng Studio 与系统的 STATUS 及红灯清单。本方案不设延期（D-356），取代 D-335 中“其余归 0.2”与 D-350 中两项顺延的部分。唯一的外部约束是上游的 mcpp#1111，记为跟踪项。

## 0. 摘要

- **缺口 83 项**，分九组（§2）；每项写明类别（未实现、落后、缺失、未测、不一致）、来源与任务。
- **归属**（D-357，§3）：
  - **按领域分。** 交互与时间归 hanim；编辑与工作台归 mstudio；可复用的界面部件归 omui 的组件库；绘制归 mrender；会话、历史、授权与审计归 magent；规范的增补经 openmui 与 openas 的 PR。
  - **mlibs 先行。** 与领域无关、体量足以成为独立模块的能力，先作为 mlibs 的独立包，以后按毕业规则拆成仓库。新增五个包：`mlibs.statechart`、`mlibs.lottie`、`mlibs.svg`、`mlibs.signal`、`mlibs.crypto`；`mlibs.http` 从 `mlibs.utils` 独立成包；`mlibs.hash` 增加哈希链。新包都在 `modules/base`；格式的模型不依赖文字排版，文字的塑形由映射的调用方注入（D-377）。
  - **一处实现**（D-371）。一项能力在组织的各仓库里只有一处实现，由 lint `owner` 守住。现有的两处重复随之收敛：omui 开发工具自带的 WebSocket 客户端，以及骨骼专用的状态机。
- **关键设计**（§4）：
  - **状态机。** 状态机的内核在 `mlibs.statechart`，hanim 在它之上加动画的状态、过渡与绑定（D-358）。
  - **Lottie 与 SVG。** 格式模型在 mlibs，映射到 hanim 对象的部分是 `hanim.visual` 的 feature（D-359）。
  - **远程协作。** 协作的通道是 WebSocket 上的 Noise 协议，经 mwrap 的 noise-c 与 libsodium（D-365）。
    - 上游：非回环的网络、进程的用量上限与 Web 的持久存储是 `mcpplibs.os` 的三项增补（D-378）。
    - 浏览器：监听端要有 TLS，由 `mlibs.http` 的 feature `tls` 经 mbedTLS 提供（D-379）。
    - 信任：邀请、重放、私钥、撤销与链头的签名见 §4.8（D-380）。
  - **三级次序。** 十五项主要能力各写明最强者、本体系独有的做法、组合与基线（§4.13，D-382）。
- **第三方库经 mwrap**（D-376，§3.3）：补入集合包九个（pugixml、Clipper2、nanoflann、pocketfft、llhttp、wslay、libsodium、noise-c、giflib），逐个加入，CI 通过、代码质量没有问题即合入，收尾时一次发布到 mcpp-index（D-384）；Clipper2 的上游已归档，wslay 与 noise-c 久未更新，三者固定版本并各有退路（D-383）；不用第三方而自己实现的（状态机、Lottie 模型、SVG 语义、节拍分析、节点图布局、IK、GIF 调色）各有许可或架构上的理由。
- **任务 119 个，约 225 个检查点**（§5；切片 1 后按实际校准为约 138 个，比值 0.61），按十个切片推进（§7）。关键路径有两条：“加密 → 网络传输 → 远程会话 → 远程协作的工作台”，与“多窗口 → 多窗口的工作台”（§6）；两条路径上的基础任务由两条先行线提前做完（D-381）。实施拆分在 §12：三条线的分工、大任务的分步、跨线的交接点、上游的流程、完成条件与收尾。
- **验收 32 条**，机械可查（§8）。
- **第一版的七项待定按推荐定下**，各附理由（§9）。
- **两轮自我 review** 的发现与处理、风险与退路在 §11。

## 1. 原则

1. **不延期**（D-356）。每项缺口都有任务、归属、依赖与完成的证据；时间不够时只调整推进次序，不顺延功能。
2. **单一归属与四级归位**（AGENTS §2.3、§2.9）。一项能力放在它成立的最通用的一级；判据是换一个场景还用不用得上。
3. **mlibs 先行**（D-357）。
   - 与领域无关、体量足以独立的能力，先作为 mlibs 的独立包，即使现在只有一个消费者也是如此。
   - 与领域相关的映射与组合留在领域的项目里。例如 Lottie 文件的读写归 mlibs，把 Lottie 映射为 hanim 的对象归 hanim。
   - mlibs 的包以后按毕业规则（AGENTS §1）拆成自己的仓库，接口不因拆分而变。
4. **一处实现**（D-371）。同一能力在组织的各仓库里只有一处实现：别处需要就依赖它，不复制一份；发现重复就收敛到拥有者，由 lint `owner` 检查。
5. **先求超越**（D-185）。每项新能力按三级次序设计：本体系独有的性质（任意时刻可求值且逐位相同、可寻址、像素可溯源、设计服务协议、人与 Agent 对等）能否给出别人没有的做法；能否组合前沿研究；最后才是业界做法。落地时写明最强者、并排数据与差距（D-135）。
6. **三级用法**（D-338）。领域的新能力先无头可用（L0），接入 `design@1` 后在通用编辑器里可编辑（L1），再由专门的设计器提升（L2）。
7. **第三方库经 mwrap**（D-56、D-355、D-376）。有合适且许可允许的库就用，一律经 mwrap 以模块使用；集合包里没有的按 mwrap 的规范补入：每个库一个 PR，CI 通过、代码质量没有问题即合入；发布（标签、GitCode 镜像、mcpp-index）在收尾时一次做完，在那之前本仓库经钉到提交的项目索引引用（D-384，§12.4）。只有许可不允许（GPL、AGPL、限非商用）、与单一归属冲突（会带入第二个已有能力的实现，例如第二个塑形器）、或形状不合（例如编译期定义的状态机）时才自己实现，理由写在 §3.3。
8. **在当前版本之内，门不变**（D-382）。
   - D-356 把这些项并入 0.1.0。它们属于已有的引擎、框架与产品，不开新引擎、新品类、新作品（D-190）；新的 mlibs 包是库。
   - 0.1.0 的十一条发布门照旧适用：预览级的五项（§9 第 7 项）计入“一级平台的稳定与预览项红灯为 0”；其余按实验级的门槛（一级平台能构建、一条无头验证、README 的“实验”节，D-199）。
   - 每项能力在平台表里四个一级平台各有一格（D-201）。
9. **基础先行**（D-381）。关键路径上的基础任务比用到它的切片早一个切片以上做完；任务的大小在切片 1 结束后按实际的检查点数校准一次。
10. **方案留在系统元仓库**（§12.8）。本方案与对比报告只在 `.agents/docs`；切出的仓库以及向 mwrap、`mcpplibs.os`、标准仓库提的 PR，都不提本方案、系统元仓库与它的工具（D-319）。

## 2. 缺口清单

类别：
- **未实现**：方案里有，代码里没有；
- **落后**：有，但不及参照；
- **缺失**：方案与代码都没有，由对照发现；
- **未测**：没有并排数据；
- **不一致**：文档与实现不符，或同一能力有两处实现。

第四版新增的七项编号 77–83，列在所属的组里。

### 2.1 hanim

| # | 缺口 | 类别 | 来源 | 任务 |
|---|---|---|---|---|
| 1 | 通用的状态机：文档与运行时（骨骼之外） | 缺失 | 报告 §2（Rive） | ML12、HA1 |
| 2 | 数据绑定：属性与输入绑定到命名的值 | 缺失 | 报告 §2（Rive） | ML12、HA2、OM7 |
| 3 | 两幅图之间沿弧线的转动 | 未实现 | hanim STATUS | ML1、HA3 |
| 4 | 运动模糊 | 缺失 | 报告 §2（After Effects） | MR3、HA4 |
| 5 | 修剪路径、重复器、亮度与透明度蒙版、逐字形的范围选择（核对过：代码里没有；裁剪、带混合模式的图层与错开的编排已有） | 缺失 | 报告 §2；本方案的核对 | MR5、HA5 |
| 6 | 音频提示：节拍、起音、旁白的词作为时间线标记 | 缺失 | 报告 §2（Manim 的旁白同步） | ML13、HA6 |
| 7 | 二维骨骼、带权重的网格、约束 | 缺失 | 报告 §2（Spine） | MR2、HA7 |
| 8 | 三维骨骼的后续阶段：混合空间、惯性过渡、IK、动作匹配 | 未实现 | hanim STATUS | ML16、HA8 |
| 9 | 公式动画对矩阵、对齐、分情形的覆盖；推导的配方 | 落后 | 报告 §2 | HA9 |
| 10 | hanim.studio 新文档种类的设计服务侧面 | 未实现 | §25.4 的延伸 | HX6、HX7 |

### 2.2 互操作与运行时

| # | 缺口 | 类别 | 来源 | 任务 |
|---|---|---|---|---|
| 11 | Lottie 的读取与映射为 hanim 的对象 | 缺失 | 报告 §1.1；§19 | ML10、HX1 |
| 12 | Lottie 的写出 | 缺失 | 报告 §2 | ML10、HX2 |
| 13 | SVG 文档的读取（系统只有写出与路径数据的解析）与映射 | 缺失 | 报告 §2 | MW1、ML11、HX3 |
| 14 | 动图导出（APNG、WebP、GIF）；GIF 编码 | 缺失 | 报告 §2（Remotion、After Effects） | ML4、HX4 |
| 15 | 面向页面的 hanim 运行时包 | 缺失 | 报告 §2（Rive 的运行时） | HX5 |
| 16 | 由已发布的包独立使用（收口第 9 项） | 未实现 | hanim STATUS | EG6 |

### 2.3 绘制（mrender）

| # | 缺口 | 类别 | 来源 | 任务 |
|---|---|---|---|---|
| 17 | 变形目标的绘制 | 未实现 | STATUS「For 0.2」、§25.5 | MR1 |
| 18 | 二维纹理网格 | 缺失 | #7 的前提 | MR2 |
| 19 | 子时刻帧的累积（运动模糊） | 缺失 | #4 的前提 | MR3 |
| 20 | 矢量光栅在 C6 场景领先 ThorVG（新数据入台账） | 未测 | hanim README、STATUS | MR4、EV2 |
| 21 | 三维视口的叠加：网格、操纵手柄、选中轮廓 | 缺失 | #45 的前提 | MR6 |

### 2.4 基础库（mlibs、mcpplibs、mwrap）

| # | 缺口 | 类别 | 来源 | 任务 |
|---|---|---|---|---|
| 22 | 二维仿射的分解与插值 | 缺失 | #3 的前提 | ML1 |
| 23 | 保留曲线的二维路径布尔运算与偏移（`mlibs.geom` 的布尔只有三维网格） | 缺失 | #47 的前提 | ML2 |
| 24 | LaTeX 的覆盖（KaTeX 的支持表）、精度（最大 0.310 em）、MathML、更多数学字体 | 落后 | 报告 §1.1 | ML3、MW1、ML20 |
| 25 | 尺寸包含；首次布局每节点约 8 次 | 未实现 | §24.7 | SD1、ML5、OM8 |
| 26 | 项目清单声明领域（插件按领域激活） | 未实现 | §24.7 | ML6、WB3 |
| 27 | Web 上的持久存储 | 缺失 | #54 的前提 | ML7 |
| 28 | 密钥、签名、加密通道 | 缺失 | #60、#61 的前提 | ML8 |
| 29 | WebSocket 的服务端与客户端 | 缺失 | #60 的前提 | ML9 |
| 77 | `mcpplibs.os` 的网络只有本机回环，没有非回环的监听与连接 | 缺失 | 本方案的审计（os 0.4.17 的 `net`） | ML18 |
| 78 | 进程的用量上限与受限启动 | 缺失 | #58 的前提 | ML19 |
| 79 | TLS 的监听与连接（`https` 页面只能连 `wss`） | 缺失 | #62 的前提 | ML9 |

### 2.5 界面部件（omui）

| # | 缺口 | 类别 | 来源 | 任务 |
|---|---|---|---|---|
| 30 | 一个进程多个窗口；分离窗口与子窗口 | 未实现 | §1、§19 | OM1 |
| 31 | 曲线编辑部件 | 未实现 | §19 | OM2 |
| 32 | 节点图部件 | 缺失 | #42 的前提 | OM3 |
| 33 | 三维视口部件 | 未实现 | §19 | OM4 |
| 34 | 直接操作：手柄、吸附、参考线、对齐与分布、框选 | 缺失 | 报告 §3 | OM5 |
| 35 | 命令面板与键位数据 | 缺失 | 报告 §3 | OM6 |
| 80 | 多窗口的逐平台验证（Wayland 的窗口位置、macOS 的窗口所有权） | 未测 | 编辑器底座方案 §22 | OM1 |

### 2.6 内核与标准（magent、openas、openmui）

| # | 缺口 | 类别 | 来源 | 任务 |
|---|---|---|---|---|
| 36 | `design@1` 的差异与合并、空间、认领单位、资产四个侧面 | 未实现 | §19 | MK1 |
| 37 | 按领域的结构化合并 | 未实现 | §19 | MK2 |
| 38 | 事实簿的哈希链 | 未实现 | §19、D-346 | ML14、MK5、CO3 |
| 39 | 授权的地址范围与期限；代为审批的执行者 | 未实现 | §19、D-350 | SD2、MK6、MK7、CO2 |
| 40 | 远端读取的限制 | 未实现 | D-350 | MK6 |
| 41 | Agent 的角色数据包 | 未实现 | §19、D-336 | MK8、PL3 |
| 81 | 授予上的预算（次数、求值与渲染） | 未实现 | 编辑器底座方案 §13.4 | SD2、MK6 |
| 82 | 多人时工作区策略的归属 | 未实现 | 编辑器底座方案 §22.1 | MK4、CO2 |

### 2.7 Meng Studio 的编辑器与设计器

| # | 缺口 | 类别 | 来源 | 任务 |
|---|---|---|---|---|
| 42 | 状态机设计器 | 缺失 | #1 的 L2 | DS2 |
| 43 | 曲线编辑器；关键帧与摄影表 | 未实现 | §19 | ED1、ED2 |
| 44 | 动画设计器 | 未实现 | §19 | DS1 |
| 45 | 三维视口编辑器；三维设计器 | 未实现 | §19 | ED4、DS4 |
| 46 | 预览中的直接操作 | 缺失 | 报告 §3 | ED3 |
| 47 | 矢量绘制工具 | 缺失 | 报告 §3（Rive、Figma） | ED9 |
| 48 | 公式设计器；骨骼设计器（二维与三维） | 未实现 | §19 | DS3、DS5 |
| 49 | 历史浏览、回放编辑与导出 | 未实现 | mstudio STATUS（D-151） | ED5 |
| 50 | 批注与审阅 | 缺失 | 报告 §3（Figma） | ED6 |
| 51 | 控制台、日志与追踪面板 | 缺失 | 报告 §3（Unity、Unreal） | ED7 |
| 52 | 运行模式：区域里运行应用或动画 | 缺失 | 报告 §3 | ED8 |
| 53 | 编辑器的无障碍读回与界面语言 | 未测 | AGENTS §6 双视角 | ED10 |

### 2.8 工作台、平台、协作与生态

| # | 缺口 | 类别 | 来源 | 任务 |
|---|---|---|---|---|
| 54 | Meng Studio 的 Web 版 | 未实现 | §19 | ML7、WB2 |
| 55 | 多窗口的工作台 | 未实现 | §19、D-333 | WB1 |
| 56 | 打包与分发（项目、插件、资产） | 未实现 | §19 | WB4 |
| 57 | 首次布局与尺寸包含在工作台落地 | 未实现 | §24.7 | WB5 |
| 58 | 外部服务档 | 未实现 | §19、D-332 | PL1 |
| 59 | Agent 的连接器 | 未实现 | §19、D-348 | PL2 |
| 60 | 远程会话：传输、续连、离线分支 | 未实现 | §19 | MK3 |
| 61 | 身份与认证 | 未实现 | §19 | MK4 |
| 62 | 远程协作的工作台 | 未实现 | §19 | CO1 |
| 63 | 插件目录与示例插件 | 缺失 | 报告 §3（生态） | PL4 |
| 64 | meng 的领域插件（世界与实体） | 未实现 | mstudio README | PL5 |
| 65 | 资产导入器：SVG、Lottie、glTF、音频（附节拍与起音的标记）、视频；导入设置；按平台派生；资产侧面 | 未实现 | §19、D-341 | AS1–AS4 |
| 66 | 向 openmui 提 `plugin@1`、`workbench@1`、`asset@1` 中与界面相关的增补 | 未实现 | D-334 | SD3 |
| 83 | 历史的保留策略与资产块的回收 | 未实现 | 编辑器底座方案 §22 | AS5 |

### 2.9 证据与工程

| # | 缺口 | 类别 | 来源 | 任务 |
|---|---|---|---|---|
| 67 | 冷启动与编辑器指标对照 Rive、Figma、Unity、Roblox 的 Agent | 未测 | 报告 §3 | EV1、EV5 |
| 68 | GPU 批量形变的真机数据；三维确定性对照；状态机对照 Rive | 未测 | 报告 §1.1、§2 | EV3、EV4、EV8 |
| 69 | 演出的具名并排（AG3）；宣传片同路与 `eval animate`（AG4） | 未实现 | mstudio STATUS | EV6 |
| 70 | 公式：200 个公式的语料并排；与 Manim 的动画耗时扩到 10 段 | 未测 | 报告 §1.1 | EV7 |
| 71 | 两个仓库的 lint（时间线种类的拥有者；mstudio 的布局） | 不一致 | 第三轮之后的仓库 CI | EG1 |
| 72 | 现有红灯：Windows 后台写盘的读取次序（已修，待确认）、Web 上 `omui.lang.js` 停住、197（GCC 体积）、hanim 红 2 | 落后 | 第三轮 | EG2 |
| 73 | README 与 STATUS 的不一致（报告 §1.2 末段） | 不一致 | 报告 | EG3 |
| 74 | mstudio 按 §17 收敛；`mstudio-devtools`；hanim 仓库的列车与合入是手工步骤；mcpp 钉 2026.12.20.2 | 未实现 | mstudio、hanim STATUS | EG4、EG5、EG7 |
| 75 | WebSocket 有一处实现在 omui 的开发工具里（`cdp.cppm`），通用库里没有 | 不一致 | 本方案的审计 | ML9、EG8 |
| 76 | 归属检查只覆盖 math、hash、motion 三项 | 落后 | AGENTS §2.3 | EG8 |

## 3. 归属与复用（D-357、D-371）

### 3.1 mlibs 与其下

| 拥有者 | 新增 | 理由 | 复用已有的 |
|---|---|---|---|
| `mlibs.statechart`（新，`modules/base/statechart`） | 层次状态、并行区域、带类型的输入（布尔、数值、触发、枚举）与条件、事件；运行是输入时间线的纯函数 | 与领域无关：动画、界面流程、游戏行为、协议都用；体量足以独立 | 只用标准库（hanim 的核心因此可以依赖它）；快照的读取是 feature `json`，经 `mlibs.json` |
| `mlibs.lottie`（新，`modules/base/lottie`） | Lottie 的模型、读取、写出与校验：以 Lottie Animation Community 的规范（已批准的子集）及其 JSON Schema 为基线，规范未收录而播放器通行的特性另行标明（§4.3）；问题带 JSON 指针 | 格式本身与 hanim 无关；hanim、资产、站点与工具都会读 | `mlibs.json`、`mlibs.geom` 的路径 |
| `mlibs.svg`（新，`modules/base/svg`） | 静态 SVG 的文档模型与读取：形状、路径、组、变换、样式、渐变、裁剪、遮罩、`use`、图片；文字作为数据（文字段、字体与位置的属性）留在模型里，不在这里塑形 | 格式；hanim 的导入、资产与 omui 的图标共用 | XML 经 mwrap 的 pugixml；`mlibs.geom` 的 `parse_path_data` |
| `mlibs.signal`（新，`modules/base/signal`） | 起音检测、节拍与速度估计、响度包络 | 信号处理与领域无关；时间线的标记与游戏的音乐响应都用 | FFT 经 mwrap 的 pocketfft |
| `mlibs.crypto`（新，`modules/base/crypto`） | 密钥、Ed25519 签名、AEAD；分区 `:noise` 提供 Noise XX 的握手与传输 | 加密是通用能力；身份、协作、打包的签名共用；第三方之上的一层契约（D-355） | mwrap 的 libsodium 与 noise-c；私钥存在 `mcpplibs.os` 的 `keyring` 里 |
| `mlibs.http`（从 `mlibs.utils` 独立，`modules/base/http`） | HTTP/1.1 与 WebSocket（RFC 6455）的服务端与客户端；背压；feature `tls`：监听与连接的 TLS | `mlibs.utils` 这一层只许标准库，带第三方的解析进不去；面对的是不可信的网络输入。现有自己写的 HTTP 帧（`mlibs.http.api`）由 llhttp 取代，它的使用者（omui 开发工具的浏览器与 `cdp`、`omui` 命令行的页面）与 `cdp.cppm` 里的 WebSocket 一起迁到这里 | 解析经 mwrap 的 llhttp，帧经 wslay，TLS 经 mbedTLS（已在集合包）；收发经 `mcpplibs.os` 的 `net`（非回环的部分是 ML18）；Web 上只有客户端，用浏览器的 WebSocket |
| `mlibs.hash`（在 `modules/base/utils/src/hash`） | 只追加的哈希链及其验证 | 哈希的唯一归属；事实簿、资产清单、列车记录共用 | SHA-256 |
| `mlibs.math` | 二维仿射的极分解与插值 | 数学的唯一归属；三角函数用 `det::` | 三维的分解（T1） |
| `mlibs.geom` | 保留曲线的二维路径布尔运算与偏移；N 维最近邻；操纵手柄的轴与平面投影 | 几何的唯一归属 | 多边形的布尔与偏移经 mwrap 的 Clipper2（顶点带回原曲线段，结果恢复为曲线）；最近邻经 nanoflann；二维路径与展平、`Ray`、`Bvh` |
| `mlibs.text` | LaTeX 覆盖、精度、MathML Core 的读写、STIX Two Math 字体包 | 排版的唯一归属 | 结构树、附录 G、MATH 槽位；XML 经 mwrap 的 pugixml |
| `mlibs.image` | GIF 编码；调色 | 图像编解码的归属 | 编码经 mwrap 的 giflib；APNG 与动画 WebP 的编码 |
| `mlibs.layout` | 尺寸包含；首次布局的测量次数 | 布局的归属 | 节点缓存 |
| `mlibs.project` | 清单的 `domains`；插件作为包的贡献 | 项目模型的归属 | 贡献（D-313） |
| `mlibs.ops` | 由操作目录生成 wasm 的 JS 接口 | 目录到 C++ 表、清单与参考的生成已在这里，不另起生成器 | 目录的读取 |
| `mlibs.delivery` | 带签名的分发清单 | 交付清单的归属 | 清单与预算 |
| `mcpplibs.os`（上游 PR，三项，D-378） | Web 的持久存储（OPFS）；非回环的 TCP 监听与连接（IPv4 与 IPv6）；进程的用量上限与受限启动 | 平台相关代码经由它（AGENTS §4）。0.4.17 的 `net` 只有本机回环；`process` 能启动与读用量，不能设上限 | `fs`、`net` 的回环、`ipc::connection`、`process`、`keyring` |
| mwrap（集合包） | 九个库（§3.3） | 第三方一律以模块使用（D-355、D-376） | 集合包的流程；已有的 SDL3、HarfBuzz、manifold、cgltf、basis_universal、miniaudio、libvpx、QuickJS 等 |

### 3.2 引擎、框架与产品

| 拥有者 | 新增 | 理由 | 复用已有的 |
|---|---|---|---|
| mrender | 变形目标、二维纹理网格、子时刻帧的累积、视口叠加、光栅性能 | 一切绘制归 mrender；`mrender.vector.svg` 仍是显示列表的写出，它是渲染的一种输出，与 `mlibs.svg` 的读取不重复 | `frame.at`、CPU 参考与 GPU 同源、显示列表 |
| hanim 核心 | 动画状态机（状态是可播放的值，过渡经仲裁）、绑定、弧线转动、快门采样、标记轨道、范围选择 | 通用动画的唯一归属；状态机的内核用 `mlibs.statechart`，核心只在 feature `machine` 下依赖它（AGENTS §3 的依赖表与闭包规则随 HA1 更新） | 程序与仲裁、配方、`hanim.timeline`、错开的编排 |
| `hanim.visual` | feature `lottie`、`svg`：`mlibs.lottie`、`mlibs.svg` 的模型与 hanim 对象、程序之间的映射（导入与导出） | 映射到视觉对象是 hanim 的事，格式不是。`hanim.visual` 在 gfx 层，不依赖文字排版：文字的塑形由调用方注入（与已有的 `GlyphOutline` 同一模式），`hanim.studio` 用 `mlibs.text` 提供 | 视觉表示 |
| `hanim.skeleton` | 二维骨骼与网格；三维的混合空间、惯性过渡、IK、动作匹配；骨骼的状态机改用 hanim 的状态机 | 骨骼动画的归属；IK 解算在骨骼的类型上，组织里没有离开骨骼的使用者（出现时下沉到 `mlibs.math`） | 通道、ACL、混合；`mlibs.geom` 的最近邻 |
| `hanim.studio`（`apps/hanim`） | 新文档种类及其侧面；导入、导出命令 | hanim 的设计服务 | `design@1` 的六个侧面 |
| omui 组件库 | 四个新包 `omui.ui.curve`、`omui.ui.graph`、`omui.ui.viewport`、`omui.ui.manipulate`；命令面板与键位是 `omui.ui.base` 的 feature `palette` | 界面部件，应用与 mstudio 共用；mlibs 不依赖界面。四个包各有成立的理由（D-99、D-194）：曲线与直接操作可独立复用，节点图依赖画布，视口依赖 mrender 的场景（依赖隔离）；命令面板没有自己的依赖，不单独成包 | `omui.ui.canvas`、`omui.ui.timeline`、数字输入的拖动调值 |
| omui 宿主 | 多窗口与分离窗口；信号接到 hanim 的输入 | 窗口归 omui（AGENTS §2.8） | 窗口的设备按需建立（UI10） |
| magent | 四个新侧面、结构化合并、远程会话、身份、授予的范围与期限、代为审批、`role@1` | 会话、历史与授权的归属 | K2 的游标、K3 的属性级日志、认领、`Facts`、`control::covers`；`mlibs.crypto`、`mlibs.http`、`mlibs.hash` |
| openas、openmui | 授予的地址范围与期限、代为审批的执行者；尺寸包含；界面相关的增补 | 规范层面的名字与语义（AGENTS §3） | — |
| meng | 世界与实体的领域插件 | 领域插件随领域走（D-337） | `design@1` |
| mstudio | 编辑器类型、五个设计器插件、多窗口与 Web 版的工作台、外部服务档的宿主、连接器、打包与分发、导入的调度、中继程序 | 编辑行为与产品 | 工作台、插件宿主、`mstudio.plugin.cts`、`omui::film_show`、`meng.video` |

### 3.3 第三方库（D-376）

**补入 mwrap 集合包的九个**（D-384）。每个库一个 PR，由线 A 提前做（§7）；CI 通过、代码质量没有问题即合入，不逐批发布。九个在收尾时随集合包的一个版本一次发布到 mcpp-index；在那之前本仓库经钉到提交的项目索引引用（§12.4）。

上游的状态（2026-12-21 查）：Clipper2 的仓库已在 2026-10 归档；wslay 最后一次改动在 2022-08，noise-c 在 2024-07；其余六个都在维护。这三个固定版本，源码在集合包的 `upstreams/` 里，缺陷由 wrap 的补丁修；退路与重启条件见 §11.2（D-383）。

| 库（许可） | 用途 | 使用者 | 选它的理由 |
|---|---|---|---|
| pugixml（MIT；索引已有 `compat.pugixml`） | XML 的读取 | `mlibs.svg`、`mlibs.text`（MathML） | 快、完整、无依赖；DOM 形状合用 |
| Clipper2（BSL-1.0） | 多边形的布尔与偏移 | `mlibs.geom` | 多边形布尔的业界参照，健壮；整数坐标，结果逐位确定；顶点可带一个整数（`USINGZ`），用来把结果恢复为原曲线段；上游已归档，代码稳定 |
| nanoflann（BSD-2） | N 维最近邻（k-d 树） | `mlibs.geom`（动作匹配） | 只有头文件，建树确定 |
| pocketfft（BSD-3） | FFT | `mlibs.signal` | NumPy 与 SciPy 所用的实现；关闭浮点收缩编译；跨平台逐位相同由测试守住，不满足时在配方里用 `det::` 求旋转因子 |
| llhttp（MIT） | HTTP/1.1 的解析 | `mlibs.http` | Node.js 的解析器，不自带收发，收发留给 `mcpplibs.os` |
| wslay（MIT） | WebSocket 的帧 | `mlibs.http` | 只做帧，收发由回调交给 `mcpplibs.os`；IXWebSocket 与 uWebSockets 自带套接字与事件循环，前者也没有服务端，所以不用；RFC 6455 不再变，上游久未更新不影响使用 |
| libsodium（ISC） | X25519、ChaCha20-Poly1305、Ed25519、BLAKE2 | `mlibs.crypto` | 难以误用的接口；Ed25519 签名本身就是确定的；Web 上可用 |
| noise-c（MIT） | Noise 协议框架（libsodium 后端） | `mlibs.crypto:noise` | 握手不自己写；有公开的测试向量；上游久未更新，退路是在 libsodium 的原语上只实现 XX 一个模式，由同一批向量检查（§11.2） |
| giflib（MIT） | GIF 的编码 | `mlibs.image` | 标准实现 |

已在集合包、本方案直接用的：
- 编辑与几何：QuickJS（脚本插件）、manifold（三维布尔）；
- 窗口与文字：SDL3（多窗口）、HarfBuzz 与 FreeType（文字与公式）；
- 资产：cgltf 与 tinygltf（glTF）、basis_universal（按平台派生的纹理）、libwebp 与 libpng（动图）；
- 音视频：miniaudio、dr_libs 与 Opus（音频解码）、libvpx（视频）。

mbedTLS 已在集合包，本方案用在一处：`mlibs.http` 的 feature `tls`（D-379）。内容的保密与认证仍由端到端的 Noise 承担；TLS 只为让浏览器连得上（`https` 页面只能连 `wss`），以及让桌面连到带 TLS 的中继。ThorVG（MIT，索引已有）只作 C6 与 Lottie 符合性的参照，不进成员。

**自己实现的，与理由**：

| 能力 | 看过的库 | 理由 |
|---|---|---|
| 状态机的内核 | Boost.SML、hfsm2、tinyfsm、uSCXML、Qt SCXML | 前三者在编译期以 C++ 类型定义状态机，这里的状态机是运行时编辑的数据文档，并要按输入时间线寻址；SCXML 的解释器体量大，Qt 的是 LGPL |
| Lottie 的模型与读写 | ThorVG、Skottie、rlottie 的加载器 | 都绑在各自的渲染器上，没有可单独使用的模型与写出 |
| SVG 的语义（样式、`use`、变换、渐变、裁剪、文字） | usvg、nanosvg、lunasvg | usvg 关闭 `text` 时静默丢弃 `<text>`，打开时带入自己的塑形器（harfrust 或 rustybuzz），成为第二个塑形实现；nanosvg 也丢弃文字；lunasvg 用自己的字体引擎。XML 用 pugixml，语义自己写；文字留在模型里，由映射的调用方用 `mlibs.text` 塑形 |
| 节拍与起音 | aubio、Essentia、QM-DSP、BTrack、madmom | 前四者是 GPL 或 AGPL，madmom 的模型限非商用；算法（谱通量的起音、动态规划的节拍跟踪）建在 pocketfft 上 |
| 节点图的自动布局 | OGDF、adaptagrams | OGDF 是 GPL，adaptagrams 是 LGPL；分层布局自己写 |
| IK 与动作匹配 | ozz-animation | 它自带采样、混合与骨骼的整条管线，会与 `hanim.skeleton` 重复（D-371）；最近邻用 nanoflann |
| GIF 的调色 | libimagequant | GPL；中值切分自己写，结果确定 |
| 公式排版 | MicroTeX | §25.2 已定：它有自己的绘图接口，确定性与接入显示列表都要另做 |

## 4. 关键设计

### 4.1 状态机与数据绑定（D-358）

- **两层。**
  - `mlibs.statechart` 是内核，与领域无关：层次状态、并行区域、带类型的输入与条件、事件。
  - hanim 在它之上提供动画状态机：状态是 hanim 任何可播放的值（程序、配方、片段、另一台状态机）；转移的过渡复用引擎的仲裁，打断时带上速度；文档种类 `machine@1` 由 `hanim/define` 声明。
  - `hanim.skeleton` 的 `StateMachine` 改为它的一个用法，不保留第二份实现。
- **做法。**
  - ① 本体系独有的做法：状态机的运行是输入时间线的纯函数。输入的变化记成一条通道，所以任意时刻可寻址、逐位重放；Agent 用同一组 `design@1` 操作读写状态、转移与输入。Rive 的状态机按帧推进，不提供这两点。
  - ② 组合：引擎已有的仲裁与速度延续。
  - ③ 基线：Rive 的状态机与数据绑定。
- **输入时间线的大小。** 只记变化，并带检查点：寻址从最近的检查点重放。制作时全部保留；运行时可以设保留的时长，更早的部分折叠成一个检查点，之后只能寻址到保留的范围之内。长时间运行的应用因此不会无限增长。
- **条件不引入表达式语言。** 条件是对输入的比较及其与或非。这样内核可在任何层使用：omui 的表达式语言属于规范层，在 hanim 之上。
- **数据的种类。** 内核定义状态机结构的类型与它的 JSON 读取，不拥有 xdef 的种类。`machine@1` 由 hanim 拥有（`hanim/define`），其中状态机的结构一节按内核的读取器读；别的领域用内核时声明自己的种类，结构一节相同。
- **预算。** 推进与绑定在每帧路径上：零分配、没有虚函数，基准入 `tests/bench`。
- **绑定。**
  - 状态机的输入就是一组命名、带类型的值，在安全点通知变化。
  - hanim 的属性可以绑定到这些值上，可带映射（区间映射、hanim 的曲线），可以双向。
  - omui 把信号接到输入上（OM7）；meng 的游戏状态以同样方式接入；hanim 不认识 omui。

### 4.2 弧线转动与运动模糊（D-360）

- **弧线转动。** 匹配后的每个部件求出两端之间的相似变换（`mlibs.math` 的二维极分解）：转角按角度插值，缩放按对数插值，平移随转动中心走；剩下的形状差按直线插值。部件因此沿弧线运动。配方 `turn` 也用于 omui 树的展开箭头。
- **运动模糊。**
  - ① 做法：纯动画是时间的函数，快门区间内的每个子时刻都能精确求值；hanim 给出子时刻的帧，mrender 加权累积。不用速度缓冲近似，因为在转动与形变处，速度近似是错的。
  - 样本数受预算约束；结果逐位确定；GPU 走同一份契约。
  - 一帧的开销随样本数成倍增加，所以默认只在导出时开；实时播放按帧预算取样本数，预算不够时降到 1（没有模糊），不掉帧。

### 4.3 互操作（D-359）

- **Lottie。**
  - `mlibs.lottie` 的基线是 Lottie Animation Community 的规范。规范只收录已批准的子集（合成、图层、形状、资产、属性与值），并附 JSON Schema；校验按它做，问题带 JSON 指针。
  - 规范未收录而播放器通行的特性（文字图层、重复器、时间重映射、效果、表达式的源文本，以 lottie-web 与 ThorVG 的行为为参照）也读进模型，各自标明“规范之外”。不认识的字段原样保留，写出时不丢。
  - `hanim.visual` 的 feature `lottie` 把模型映射为 hanim 的对象与程序（导入），也把程序映射回模型（导出 Lottie 能表达的子集；表达不了的可以选择烘焙成逐帧的关键帧，体积的增长会报出）。不能映射的部分逐项拒绝，带 JSON 指针与出路，绝不静默丢弃；表达式不求值，导入时报出。
  - 对照：与 ThorVG 在采样时刻上比较像素；C6 改用真实的 Lottie 文件，同一个文件交给两边播放。
- **SVG。**
  - `mlibs.svg` 读取静态 SVG 的文档模型：XML 经 mwrap 的 pugixml 读取，路径数据用 `mlibs.geom` 已有的 `parse_path_data`，样式、`use`、变换、渐变、裁剪等语义自己实现（理由见 §3.3）；`<text>` 作为数据留在模型里。
  - `hanim.visual` 的 feature `svg` 把模型映射为对象。文字的塑形由调用方注入（`hanim.studio` 用 `mlibs.text` 提供）；没有注入时文字被拒绝并带出路，不静默丢弃。Lottie 的文字图层同样。
  - `mrender.vector.svg` 仍负责把显示列表写成 SVG；读与写的模型不同，归属也不同。
- **动图与视频。** 动图（APNG、WebP、GIF）由 `hanim render` 经 `mlibs.image` 写出；视频由 mstudio 经 `meng.video` 写出（hanim 在 meng 的媒体内核之下）。
- **页面运行时。**
  - 内容：wasm 模块加 JS 接口，可载入文档或 Lottie、播放、寻址、设输入。
  - 生成：接口由 `mlibs.ops` 从操作目录生成，不另起生成器。
  - 用途：供 oweb 与站点使用；发布见 §9 第 3 项。

### 4.4 骨骼（D-361）

- **二维骨骼**（`hanim.skeleton`，与三维共用通道、片段、混合与压缩）：
  - 骨骼、插槽与附件、皮肤；
  - 带权重的网格（二维的线性混合蒙皮）；
  - 约束：一到两节的 IK、FABRIK 链、路径约束、变换约束，以及经 `mlibs.dynamics` 的弹簧物理。
  - 网格由 mrender 的二维纹理网格绘制；不读取 Spine 的专有格式。
- **三维的后续阶段**：
  - 一维与二维的混合空间；
  - 惯性过渡；
  - IK：两节、FABRIK 或 CCD、注视，以及经 `mlibs.geom` 射线的落脚锁定；
  - 动作匹配：特征库与 `mlibs.geom` 的 N 维最近邻，结果确定，有耗时预算。

### 4.5 公式

- **排版**（`mlibs.text`）：
  - 覆盖：以 KaTeX 的支持表为清单，覆盖到 95% 以上（环境 `aligned`、`gathered`、`cases`、`array` 与各类矩阵，`\text`、`\operatorname`、`\color`、上下大括号、可伸缩箭头、`\boxed`、`\phantom`、间距与字体命令）。
  - 精度：查出最大 0.310 em 偏差的根因，与 XeTeX 的最大偏差降到 0.05 em 以内；语料从 16 个扩到 200 个以上。
  - 格式与字体：MathML Core 的读写（XML 与 `mlibs.svg` 共用一个 wrap）；增加 STIX Two Math（OFL）。
- **动画**（`hanim.math`）：矩阵按行列、对齐方程按列、分情形按分支的结构形变；推导的配方 `derive`。

### 4.6 界面部件与编辑器（D-362、D-363）

- **新部件进 omui 的组件库，mstudio 只组合成编辑器类型。** 组件只画状态，不写动画（lint `motion`）；视口的相机飞行按 `MOTION-OK:` 写明。

  | 部件 | 内容 | 用于 |
  |---|---|---|
  | `omui.ui.curve` | 贝塞尔与缓动的手柄、多条曲线、缩放、吸附、键盘操作 | 曲线编辑器；应用的缓动选择 |
  | `omui.ui.graph` | 节点、端口、连线、选择、自动布局；建在 `omui.ui.canvas` 上 | 状态机设计器 |
  | `omui.ui.viewport` | mrender 场景进视图；环绕、平移、缩放；`frame.at` 点选；操纵手柄（mrender 绘制，`mlibs.geom` 投影） | 三维视口编辑器 |
  | `omui.ui.manipulate` | 二维的手柄、吸附、参考线、对齐与分布、框选 | 直接操作；omui 自己的设计模式 |
  | 命令面板（`omui.ui.base` 的 feature `palette`） | 任一目录的操作作为命令；键位是数据（`keymap@1`），冲突会报出 | 工作台；应用 |

- **编辑器**（`mstudio.editors`）：曲线、关键帧与摄影表、直接操作、三维视口、历史浏览与回放编辑、批注、控制台与追踪、运行模式、矢量绘制。
  - 每个手势是一次编辑、一条历史，经领域目录的操作写入；拖动时自动认领，人优先。
  - 矢量绘制的布尔运算用 `mlibs.geom`。
- **设计器**是插件（`modules/plugins/<名>`），包括动画、状态机、公式、三维、骨骼五个。
  - 每个都通过 `mstudio.plugin.cts`，至少一个由 Agent 在开发模式里实时设计出来。
  - 通用编辑器已有的能力不复制进设计器。

### 4.7 多窗口与 Web 版（D-364）

- **多窗口**归 omui 的桌面宿主：
  - 一个进程多个窗口，每个窗口一棵语义树，Agent 端点按窗口寻址。
  - `workbench@1` 增加窗口；区域可以分离与归位，地址不随之变化（D-333）。
  - Android 与 Web 只用区域，并写明。
  - 逐平台验证：Wayland 不让应用决定窗口的位置，macOS 的子窗口归属不同；每个平台的状态记入平台表（D-201）。
- **Web 版**与桌面是同一份代码：
  - 工作台与编辑器运行在 `omui.host.web` 上；脚本插件跑在页面自己的引擎上；
  - 历史与资产存在 OPFS 中（经 `mcpplibs.os`）。Web 的构建是单线程，而 OPFS 的同步读写只在 worker 里可用，所以做成写在后面：
    - 读写先落在页面内存里的文件系统，随后异步写到 OPFS；启动时在进入主循环之前载入。
    - 一次提交在它的 OPFS 写入完成后才算落盘；界面显示尚未落盘的状态，这一段窗口写进已知局限。
  - Agent 经页面的端点接入；
  - 远程协作里 Web 版只能发起连接：作加入方，或经中继作权威（§4.8）；
  - 与桌面逐项对照的用例；在 Chromium 上实测，Firefox 与 WebKit 的状态记入平台表。

### 4.8 远程协作、身份与审计（D-365、D-366）

- **权威。** 一个工作区仍只有一个权威（D-339 不变）。权威自身就是服务端，远程参与者的会话直接连到它。
- **中继。** 两边都在网络地址转换之后时，经 `mstudio relay` 转发。中继只转发加密的帧、看不到内容，可由任何人自己运行；房间号不可猜，中继不存数据，带连接数与速率的上限。
- **通道。**
  - 协议是 `Noise_XX_25519_ChaChaPoly_SHA256`，跑在 WebSocket 上。双方凭静态密钥相互认证，内容的保密与认证不依赖证书体系。
  - 中继看不到内容。
  - 浏览器一侧（D-379）：OPFS 要求安全上下文，Web 版的页面因此在 `https` 下，只能连 `wss`。监听端（权威或中继）用 `mlibs.http` 的 feature `tls` 出示使用者提供的证书，或放在使用者自己的反向代理之后；内层仍是 Noise。桌面之间不需要证书。浏览器只认它信任的证书，所以局域网里让 Web 版加入，实际要经一台带公开证书的中继，或一张本机已信任的证书；写进已知局限。
  - Web 版不能监听：它作加入方，或经中继作权威。
- **身份与签名**（D-380）。
  - 身份是 Ed25519 密钥。私钥在桌面存进系统的钥匙串（`mcpplibs.os` 的 `keyring`）；Web 上存在本来源的 OPFS 里，强度低于钥匙串，写进已知局限。
  - 写入事实簿的请求带签名。签名覆盖本次握手的哈希与会话内递增的序号，重发或换一个会话都无效；Ed25519 的签名本身是确定的，审计可以重放验证。
  - 邀请是权威签名的授予（地址范围、期限、预算），带权威的公钥与地址。加入方握手时核对这把公钥，中间人因此换不了权威。邀请或者发给一把已知的公钥，或者带一次性的口令：口令在第一次握手时绑定到加入方的密钥，随后失效。
  - 撤销是一条事实，立即生效，被撤销者的会话随之关闭。
  - 工作区的策略（`policy@1`）的主人是创建工作区的密钥；“改策略”本身是一项可以授予的操作，每次修改是一条带签名的事实。
- **原语**取自 `mlibs.crypto`，下面是 mwrap 的 libsodium 与 noise-c：握手不自己写，原语只有一个实现。
- **续连。** 断开后凭 K2 的游标续连；离线的编辑成为一条分支，重连时经结构化合并合入。
- **权威离线与移交。** 权威离线时，各参与者在离线分支上继续，权威回来后合入。移交权威是策略的主人签名的一条事实：新的权威持有完整的历史，从这条事实之后接受连接。没有这条事实而另起的权威只是一个分叉，合入时按分支对待。
- **签名的范围。** 只有成为事实的请求签名；拖动中的中间值不成为事实，也不签名。
- **授权。** 授予的地址范围、期限、预算（次数、求值与渲染）与代为审批的执行者作为 openas 的增补进入规范（一次增补一个 PR，各打补丁版本），mstudio 不另设授权模型。远端对他人记录的读取按授予限定。
- **审计。** 事实簿用 `mlibs.hash` 的哈希链，提供验证命令；篡改任一条都能被查出。链头由权威签名；每个参与者保留自己见到的最后一个链头，重连时核对。只有哈希链时权威可以整条重算，有了签名与各方保留的链头，权威事后改写历史也能被查出。
- **无头。** 邀请、加入、授予、撤销与验证都是目录里的操作，不开界面可以走完一次协作（`mstudio` 的命令行与 MCP）。

### 4.9 外部服务档、连接器与角色（D-367）

- **外部服务档。**
  - 插件是独立进程，只说设计服务与操作，没有界面；需要界面时由脚本插件提供。
  - 进程经 `mcpplibs.os` 的 `process` 启动、`ipc` 通信（mpal 没有启动这一项）；崩溃被隔离。用量由宿主读取，超出时结束进程；硬上限与对文件、网络的限制是 os 的增补（ML19），哪个平台能限制到哪一步记入平台表，限制不到的写明。
  - 不可信的输入默认走这一档；带指令样文字的内容以带来源的数据到达 Agent（D-348）。
- **连接器**：`mstudio connect <客户端>` 写出 Claude Code、Codex、Cursor 等客户端指向工作台端点的 MCP 配置（`agent` 一级是 omui 的 agent 命令的挂载，连接器不放在它之下）；连接器本身是服务插件，mstudio 不内置模型。
- **角色**：magent 的数据种类 `role@1`（说明、默认档位、可用主体、审阅职责）。

### 4.10 资产与分发（D-368）

- **导入器各归格式的拥有者**：
  - SVG 与 Lottie：模型在 `mlibs.svg`、`mlibs.lottie`，映射在 `hanim.visual`；
  - glTF：`mrender.asset`；
  - 音视频的解码：meng 的媒体内核；节拍与起音的标记：`mlibs.signal`；
  - 图片与字体已有。
- **`mstudio.assets` 只调度**导入，记录来源与许可，提供资产侧面。
- **派生与打包。**
  - 派生产物按平台生成，按输入的哈希缓存。
  - `mstudio pack` 打包项目、插件与资产，清单复用 `mlibs.delivery`，签名用 `mlibs.crypto`。
  - 插件是带贡献的 mcpp 包（D-313），从包索引发现与安装，不另设一个插件注册表；装好的插件先过它的套件再启用。
  - 套件查的是行为，不是安全边界。信任按档位：脚本插件在 QuickJS 里，只碰得到声明过的操作；内置（C++）插件与宿主同权，只装来源可信、清单签名可验证的；来源不明的走外部服务档。
- **保留与回收**（AS5）。历史的保留策略是工作区的数据（保留哪些分支、多久）；不再被任何保留的历史引用的资产块可以回收。回收是一条事实，可以先预演。

### 4.11 一处实现（D-371）

- **规则。** lint `owner` 由一张表驱动：每项能力对应它的拥有者包和识别特征，例如：
  - RFC 6455 的握手常量；
  - SVG 元素与 Lottie 图层的解析入口；
  - 状态机的类型；
  - 哈希链；
  - FFT。

  拥有者以外的成员出现这些特征时报出。它扩展现有的 `math`、`hash`、`motion` 三项检查，有意的例外写 `OWNER-OK:` 与理由。
- **已知的重复**在表里带 `until`：检查照常报出并注明 `until`，但不计为问题；收敛它的任务完成时这一格删去，验收时表里没有 `until`。这样 lint 从切片 0 起就能拦住新的重复，不必等现有的收敛完。表随仓库导出，`until` 写收敛的改动本身，不写本方案的任务号（§12.8）。
- **识别特征在字面量里的**（协议常量、格式的键）带 `strings`：规则读去掉注释、保留字面量的代码。
- **审计的结果**（2026-12-21）：
  - XML 的读取、FFT、签名与 TLS 在成员里没有第二处；HTTP 的帧只在 `mlibs.utils`。
  - 规则实现后（EG8）查出三处已知的重复，各带 `until`：omui 开发工具的 WebSocket 握手（ML9 收敛）、`hanim.skeleton` 的状态机类型（HA1）、并排基准自己写出 Lottie 文件（EV2 改用 `mlibs.lottie`）。
  - gongfu 的 `Mode` 是比赛状态里的一个字段，按帧数据推进、随回滚整块复制，不是通用状态机，记 `OWNER-OK:`。
- **首批收敛：**
  - omui 开发工具的 WebSocket 客户端（`cdp.cppm`）改用 `mlibs.http`；
  - `hanim.skeleton` 的状态机改为 hanim 的状态机；
  - `mlibs.http` 从 `mlibs.utils` 独立。
- **范围。** 跨仓库也算：表随系统的仓库表（`system.repos.xdef.ts`）一起导出，每个仓库的 lint 读同一张表。

### 4.12 证据（D-369）

- 报告 §2、§3 中每个“领先、持平、落后”在台账里有一行，带数据与口径。
- 对闭源产品的对照规则：
  - 用免费档或已有的账号：Rive 的 Agent 自 2026-04-30 起对免费档开放，Roblox Studio 免费，Unity 的助手有试用期，Figma 的画布 Agent 需 beta 资格；
  - 遵守它们的服务条款，结果只作内部证据，条款允许时才对外引用；
  - 测不了的写明原因与口径，这一项不算领先。
- 开源的对照（Manim 与 Remotion 的技能、Godot 的 MCP、ThorVG、three.js、Blender）在同一台机器上实测。
- 跨实现的像素与面积对照（与 ThorVG、Skia PathOps、XeTeX）是台账里的数：第一次实测后登记，此后只收紧。门是精确的那一部分：自身的往返相同、两次逐位相同、不静默丢弃。

### 4.13 三级次序（D-185、D-382）

每项主要能力按 ① 本体系独有的做法、② 前沿研究与组合、③ 基线的次序写。“领先”要等 EV 任务与各任务的并排数据；没有实测的不算。

| 能力 | 最强者 | ① 独有的做法 | ② 组合 | ③ 基线 |
|---|---|---|---|---|
| 状态机与绑定 | Rive | 运行是输入时间线的纯函数：任意时刻寻址、逐位重放；Agent 用 `design@1` 读写 | 引擎的仲裁与速度延续 | Rive 的状态机与数据绑定 |
| 运动模糊 | After Effects、Blender | 快门内每个子时刻精确求值再累积，转动与形变处也正确 | 只对在动的对象重复求值 | 速度缓冲的后处理 |
| 弧线转动 | Manim 的 `TransformMatchingShapes` | 匹配与转动都是时间的函数，可寻址；同一配方用于界面 | 二维极分解 | 直线插值 |
| Lottie 与 SVG | ThorVG、lottie-web、Skottie | 不能映射的逐项拒绝并带指针与出路；导入后每个对象有地址，人与 Agent 可以接着编辑；能写回 Lottie | 规范的 JSON Schema 做校验 | 播放器的特性覆盖 |
| 二维骨骼 | Spine | 二维与三维共用通道、片段、混合与压缩；姿势是时间的函数；权重绘制是带历史的操作，Agent 也能做 | 约束里的弹簧经 `mlibs.dynamics`，结果确定 | Spine 的网格与约束 |
| 惯性过渡与动作匹配 | Unreal Engine 的 Motion Matching | 结果逐位确定，可重放、可寻址 | 惯性过渡（Bollo，GDC 2018）、动作匹配（Clavet，GDC 2016） | Unreal 的实现 |
| 二维路径布尔 | Skia PathOps | 求交在整数网格上，跨平台逐位相同；结果的每一段带回原曲线段的地址 | Clipper2 的多边形内核加曲线的恢复 | PathOps |
| 节拍对齐 | Manim 的旁白同步、librosa | 标记是时间线上有地址的数据；分析确定，可重放 | 谱通量的起音、动态规划的节拍跟踪（Ellis，2007） | librosa 的 `beat_track` |
| 公式 | KaTeX、Manim | 见编辑器底座方案 §25：结构树、逐项的形变 | — | KaTeX 的覆盖、XeTeX 的精度 |
| 界面部件（曲线、节点图、视口、直接操作、命令面板） | 各制作软件自己的编辑器 | 部件的状态在语义树上：Agent 可读可操作，读屏可读；每个手势是一条有地址的历史 | 视口的点选用 `frame.at` 的像素溯源 | 各自的编辑器 |
| 多窗口 | Blender、Unity | 每个窗口一棵语义树，Agent 按窗口寻址；区域的地址不随分离变化 | — | 可停靠的窗口 |
| Web 版 | Figma | 与桌面同一份代码、同一个 Agent 端点；不装技能的 Agent 凭页面端点冷启动 | 写在后面落到 OPFS | Figma 的 Web 应用 |
| 远程协作与审计 | Figma 的多人编辑 | 人与 Agent 同为持密钥的参与者；每次写带签名进事实簿，可重放验证；离线的编辑是分支，按属性结构化合并 | Noise；带签名、各方保留链头的哈希链 | 服务端权威、按属性后写者胜 |
| 外部服务档与连接器 | VS Code 的扩展宿主、MCP | 不可信的内容以带来源的数据到达 Agent；一份目录同时是命令行、MCP 与协议 | 进程的受限启动 | 进程隔离的扩展宿主 |
| 页面运行时 | Rive 的运行时、lottie-web | 可寻址且逐位确定；接口由操作目录生成，与命令行、MCP 同源 | — | Rive 的运行时 |

## 5. 任务

大小：S 约 1 个检查点，M 约 2 个，L 约 4 个（未经校准）。“依赖”只列本方案内的任务。

### 5.1 工程与红灯（EG）

| 任务 | 仓库（包） | 内容 | 依赖 | 大小 | 完成的证据 |
|---|---|---|---|---|---|
| EG1 | hanim、omui、mui | `timeline` 种类归 hanim（`hanim/define`，类型声明随之移动，用到它的 TS 改为从 `hanim/define` 导入）；mstudio 的仓库按 D-327 映射为根 | — | S | 两个仓库导出后的 lint 0 |
| EG2 | hanim、omui、mui | Windows 后台写盘的读取次序（`texts()` 先取待写再读盘；校准的压力用例无修复时 3000 次中 4 次失败）；Web 上 `omui.lang.js` 停住；红 197；hanim 红 2 | — | M | 各行在矩阵上转绿；197 的增长归到拥有者 |
| EG3 | hanim、mstudio | README、README.zh、STATUS 与实现对齐；C6 的新数据入台账 | — | S | `docs --check`；报告 §1.2 末段各项消失 |
| EG4 | mstudio | 按 §17 收敛：核心在根，`apps/mstudio`，`modules/` 下放 designer 与 workspace；`mstudio-devtools` | EG1 | M | lint `layout`；仓库检查用自己的工具 |
| EG5 | mui（`meng-system`） | 列车与合入对组织之外的仓库（hanim）自动化，凭该仓库的凭据 | — | S | cut-over 与合入不再需要手工步骤 |
| EG6 | hanim | 外部消费者探针由已发布的包构建 | — | S | 收口第 9 项 |
| EG7 | mui | mcpp 钉到 2026.12.20.2，执行 `mcpp clean --stale`；跟踪 mcpp#1111 | — | S | 本机与 CI 同一版本 |
| EG8 | mlibs（`mlibs-devtools`） | lint `owner`：能力到拥有者的表与识别特征，随仓库表导出；已知的重复带 `until`；`OWNER-OK:`；识别特征在字面量里的带 `strings` | — | M | 自检用例；全组织 lint 0，`until` 只有三格（ML9、HA1、EV2 收敛） |

### 5.2 hanim（HA、HX）

| 任务 | 仓库（包） | 内容 | 依赖 | 大小 | 完成的证据 |
|---|---|---|---|---|---|
| HA1 | hanim（核心，feature `machine`） | 动画状态机：状态是可播放的值，过渡经仲裁；`machine@1`；骨骼的状态机改为它的用法；AGENTS §3 的依赖表与闭包规则随之更新 | ML12 | M | 同一输入序列重放两次逐位相同；寻址到运行中的任意时刻；打断时速度连续；推进零分配；`owner` 的 `until` 清掉一格 |
| HA2 | hanim（核心） | 绑定：属性绑定到输入，可带映射，可双向 | HA1 | M | 输入的变化在下一个安全点生效；双向的往返 |
| HA3 | hanim（核心、`hanim.visual`） | 弧线转动；配方 `turn` | ML1 | M | 部件到转动中心的距离在误差内不变 |
| HA4 | hanim（核心） | 快门采样 | MR3 | M | 匀速矩形的模糊与解析解在误差内；两次逐位相同 |
| HA5 | hanim（核心、`hanim.visual`） | 修剪路径、重复器、蒙版的用法、逐字形的范围选择（建在已有的错开编排上） | MR5 | M | 各项全程采样的用例 |
| HA6 | hanim（`hanim.timeline`） | 标记轨道；步骤对齐到标记；配方 `on_beats` | — | S | 对齐的用例 |
| HA7 | hanim（`hanim.skeleton`） | 二维骨骼、插槽、皮肤、带权重的网格、约束 | MR2 | L | IK 在误差内到达目标；蒙皮按时间采样；确定 |
| HA8 | hanim（`hanim.skeleton`） | 混合空间、惯性过渡、IK、落脚锁定、动作匹配 | ML16 | L | 过渡一阶连续；匹配结果确定且在预算内 |
| HA9 | hanim（`hanim.math`） | 矩阵、对齐、分情形的结构形变；`derive` | ML3 | M | 结构形变只动变化的项 |
| HX1 | hanim（`hanim.visual` 的 feature `lottie`） | Lottie 导入的映射；文字的塑形由调用方注入 | ML10、HA5 | M | 符合性语料在采样时刻与 ThorVG 的像素差在阈值内的比例入台账；每个不支持项带 JSON 指针 |
| HX2 | hanim（同上） | Lottie 导出的映射 | HX1 | M | hanim → Lottie → hanim 采样状态相同；ThorVG 播放导出文件与 hanim 在阈值内 |
| HX3 | hanim（`hanim.visual` 的 feature `svg`） | SVG 导入的映射；文字的塑形由调用方注入 | ML11 | S | 静态测试子集的像素比对；没有注入时文字被拒并带出路 |
| HX4 | hanim（`apps/hanim`） | `hanim render --to webp\|apng\|gif\|frames` | ML4 | S | 无损格式的帧与求值逐字节相同 |
| HX5 | hanim | 页面运行时包（JS 接口由 `mlibs.ops` 生成） | HA2、HX1、ML15 | M | 页面里载入、播放、寻址、设输入的用例；`npm pack` 出的包在干净目录里安装后运行；体积预算 |
| HX6 | hanim（`hanim.studio`） | `machine` 的文档种类与结构、属性、时间侧面 | HA1 | S | `design@1` 的套件；通用编辑器不改代码可用 |
| HX7 | hanim（`hanim.studio`） | 二维骨骼与蒙版的文档种类与侧面 | HA7、HA5 | M | 同上 |

### 5.3 mrender（MR）

| 任务 | 仓库（包） | 内容 | 依赖 | 大小 | 完成的证据 |
|---|---|---|---|---|---|
| MR1 | mrender（`mesh`、`asset`） | 变形目标的绘制；glTF 的变形目标 | — | M | CPU 与 GPU 差 ≤ 1/255；Khronos 的样例模型 |
| MR2 | mrender（`vector`、显示列表） | 二维纹理网格的绘制命令 | — | M | CPU 参考与 GPU 一致；`frame.at` 回答网格 |
| MR3 | mrender（`effect`） | 子时刻帧的加权累积 | — | M | 累积两次逐位相同；GPU 一致 |
| MR4 | mrender（`raster`、`vector`） | C6 场景领先 ThorVG | — | M | 台账一行 `ahead` |
| MR5 | mrender | 亮度与透明度蒙版（缺的部分） | — | S | 用例与离屏图像 |
| MR6 | mrender（`scene`） | 视口叠加：网格、手柄、选中轮廓 | — | M | 离屏图像；叠加不改变场景像素 |

### 5.4 基础库与标准（ML、SD）

| 任务 | 仓库（包） | 内容 | 依赖 | 大小 | 完成的证据 |
|---|---|---|---|---|---|
| ML1 | mlibs（`mlibs.math`） | 二维仿射的极分解与插值 | — | S | 分解后重组的误差；端点 |
| ML2 | mlibs（`mlibs.geom`） | 保留曲线的二维布尔运算（并、差、交、异或；非零与奇偶规则）与偏移，多边形部分经 Clipper2，结果恢复为曲线并带回原曲线段的地址 | MW2 | L | 与 Skia PathOps 的面积差入台账；退化输入；两次逐位相同 |
| ML3 | mlibs（`mlibs.text`） | LaTeX 覆盖 ≥ 95%（KaTeX 支持表）；最大偏差 ≤ 0.05 em；语料 ≥ 200 | — | L | 覆盖清单；与 XeTeX、KaTeX 并排 |
| ML4 | mlibs（`mlibs.image`） | GIF 编码（giflib）与确定的调色 | MW9 | S | 解码往返；调色两次相同 |
| ML5 | mlibs（`mlibs.layout`） | 尺寸包含；首次布局每节点 ≤ 2 次 | SD1 | M | 旁边变宽时大纲的测量次数为 0；`spread_test` |
| ML6 | mlibs（`mlibs.project`） | 清单的 `domains`；插件作为包的贡献 | — | S | 读取与检查的用例 |
| ML7 | mcpplibs.os（上游 PR） | Web 的持久存储：内存里的文件系统写在后面落到 OPFS，启动时载入；落盘的通知 | — | M | os 在 Web 上的套件；重载后已落盘的数据仍在；写入完成前重载，丢的只有未落盘的部分 |
| ML8 | mlibs（`mlibs.crypto`，新） | 密钥、Ed25519、AEAD；`:noise` 的 Noise XX；建在 mwrap 的 libsodium 与 noise-c 上；私钥经 `mcpplibs.os` 的 `keyring` | MW7、MW8 | M | Noise 的公开测试向量（cacophony）、RFC 8032 的向量、Wycheproof 的子集；lint `licenses` |
| ML9 | mlibs（`mlibs.http`，从 utils 独立） | HTTP/1.1 与 WebSocket 的服务端与客户端（llhttp 解析、wslay 成帧、`mcpplibs.os` 收发；Web 上只有客户端，用浏览器的 WebSocket）；背压；feature `tls`（mbedTLS）；现有的 HTTP 帧与 omui 开发工具的 WebSocket 客户端迁入 | MW5、MW6、ML18 | L | Autobahn 的子集；断线与背压；畸形输入的用例；Chromium 连上带 TLS 的监听；`cdp.cppm` 不再自带协议，`owner` 的 `until` 清掉一格 |
| ML10 | mlibs（`mlibs.lottie`，新） | Lottie 的模型、读取、写出与校验：规范的子集按它的 JSON Schema，规范之外的特性另行标明，不认识的字段原样保留 | — | L | 社区语料读取后写出再读取，模型相等；写出的文件通过规范的 Schema；问题带 JSON 指针 |
| ML11 | mlibs（`mlibs.svg`，新） | 静态 SVG 的文档模型与读取；文字作为数据 | MW1 | L | resvg 测试集的静态子集读取（几何与样式的值与参考一致） |
| ML12 | mlibs（`mlibs.statechart`，新） | 层次状态、并行区域、带类型的输入与条件、事件；运行是输入时间线的纯函数；只用标准库，JSON 的读取是 feature | — | L | 重放逐位相同；寻址；层次与并行的语义用例；推进零分配，基准入预算 |
| ML13 | mlibs（`mlibs.signal`，新） | 起音、节拍与速度、响度包络（FFT 经 pocketfft） | MW4 | M | 已标注节拍的语料（F 值入台账）；确定 |
| ML14 | mlibs（`mlibs.hash`） | 只追加的哈希链与验证 | — | S | 篡改任一条被查出 |
| ML15 | mlibs（`mlibs.ops`） | 由目录生成 wasm 的 JS 接口 | — | M | 生成的接口与目录逐项对应 |
| ML16 | mlibs（`mlibs.geom`） | N 维最近邻（经 nanoflann），建树确定 | MW3 | S | 与暴力搜索一致；两次相同 |
| ML17 | mlibs（`mlibs.geom`） | 操纵手柄的轴与平面投影 | — | S | 投影的用例（含视线与轴接近平行） |
| ML18 | mcpplibs.os（上游 PR） | 非回环的 TCP 监听与连接（IPv4 与 IPv6），读写与 `ipc::connection` 同形 | — | M | os 的套件在四个一级平台；回环之外的两个进程互连 |
| ML19 | mcpplibs.os（上游 PR） | 进程的用量上限（内存、CPU 时间）与受限启动（文件与网络的范围），各平台做到能做的一步 | — | M | 超限的进程被结束；各平台的状态入平台表 |
| ML20 | mlibs（`mlibs.text`） | MathML Core 的读写；STIX Two Math 字体包 | MW1 | M | MathML 往返相同；两种字体的并排 |
| SD1 | openmui | 尺寸包含的布局属性（补丁版本） | — | S | 规范的 PR 合入并打标签 |
| SD2 | openas | 授予的地址范围、期限、预算，代为审批的执行者（一次增补一个 PR，各打补丁版本） | — | M | 各 PR 合入并打标签；`openas::decide` 的用例 |
| SD3 | openmui | `plugin@1`、`workbench@1`、`asset@1` 中与界面相关的增补 | WB1、PL4 | S | 规范的 PR |

### 5.5 mwrap 的补充（MW）

每个库一个任务、一个 PR：上游源码进 `upstreams/<库>`，`compat.<库>` 的描述写在集合包自己的索引目录里并带头文件测试，模块单元进 `modules/<库>`，集合包加 feature；CI 通过、自查清单通过即合入。发布在收尾时一次做（步骤与清单见 §12.4）。

| 任务 | 库 | 依赖 | 大小 | 完成的证据 |
|---|---|---|---|---|
| MW1 | pugixml（索引已有 compat，补 wrap） | — | S | 集合包的成员测试；lint `thirdparty`、`licenses` |
| MW2 | Clipper2 | — | S | 同上 |
| MW3 | nanoflann | — | S | 同上 |
| MW4 | pocketfft | — | S | 同上；关闭浮点收缩，跨平台结果的哈希相同 |
| MW5 | llhttp | — | S | 同上 |
| MW6 | wslay | — | S | 同上 |
| MW7 | libsodium | — | S | 同上；Web 上的构建 |
| MW8 | noise-c（libsodium 后端） | MW7 | S | 同上；cacophony 的测试向量 |
| MW9 | giflib | — | S | 同上 |

### 5.6 omui 与 magent（OM、MK）

| 任务 | 仓库（包） | 内容 | 依赖 | 大小 | 完成的证据 |
|---|---|---|---|---|---|
| OM1 | omui（宿主） | 一个进程多个窗口；分离窗口与子窗口；端点按窗口寻址 | — | L | 两个窗口各自的语义树；每个窗口帧 p99 ≤ 8.3 ms；Linux（X11 与 Wayland）、macOS、Windows 的状态入平台表 |
| OM2 | omui（组件库） | `omui.ui.curve` | — | M | 用例、离屏图像、键盘操作、读屏读回 |
| OM3 | omui（组件库） | `omui.ui.graph` | — | M | 同上 |
| OM4 | omui（组件库） | `omui.ui.viewport` | MR6、ML17 | L | 拖动手柄成一次操作；点像素得到对象；帧率下限 |
| OM5 | omui（组件库） | `omui.ui.manipulate` | — | M | 吸附与对齐的用例 |
| OM6 | omui（`omui.ui.base` 的 feature `palette`） | 命令面板、`keymap@1` | — | M | 键位冲突报出；目录里的每个操作可执行 |
| OM7 | omui | 信号接到状态机的输入 | HA2 | S | 绑定的用例 |
| OM8 | omui（视图） | 尺寸包含 | SD1、ML5 | S | 视图的用例 |
| MK1 | magent | `design@1` 的差异与合并、空间、认领单位（时间区间、空间区域）、资产四个侧面；样例领域 | — | L | 套件里各侧面的用例 |
| MK2 | magent | 按领域的三方合并；冲突按地址列出，以操作解决 | MK1 | M | 不同属性干净合并；同一属性列为冲突 |
| MK3 | magent | 远程会话：Noise 通道上的会话、续连、跨链路的服务质量、离线分支、权威的移交 | ML8、ML9、MK2 | L | 两个进程经网络仿真并发编辑；断开后凭游标续上；移交之后参与者连到新的权威 |
| MK4 | magent | 身份与签名；邀请（权威签名的授予，绑定密钥或一次性口令）；撤销；策略的主人 | ML8、SD2 | M | 伪造、过期、重发与撤销之后的请求被拒并带出路；权威的公钥与邀请不符时握手失败 |
| MK5 | magent | 事实簿的哈希链与验证命令；链头的签名；参与者保留并核对链头 | ML14、ML8 | M | 篡改一条被查出；权威改写历史后，参与者重连时查出 |
| MK6 | magent | 授予的地址范围、期限与预算；远端读取的限定 | SD2 | S | 范围外的写与读、超出预算的请求被拒 |
| MK7 | magent | 代为审批的执行者 | SD2 | S | 事实记下委派链 |
| MK8 | magent | `role@1` | — | S | 读取与检查；会话载入 |

### 5.7 Meng Studio（ED、DS、WB、CO、PL、AS）

| 任务 | 仓库（包） | 内容 | 依赖 | 大小 | 完成的证据 |
|---|---|---|---|---|---|
| ED1 | mstudio（`editors`） | 曲线编辑器 | OM2 | M | 一次拖动一条历史；撤销后逐字节相同 |
| ED2 | mstudio（`editors`） | 关键帧与摄影表 | — | M | 框选、整体移动、缩放时长 |
| ED3 | mstudio（`editors`） | 预览中的直接操作 | OM5 | M | 拖动成一次编辑；拖动时 Agent 的写带 `retry_after` |
| ED4 | mstudio（`editors`） | 三维视口编辑器 | OM4 | M | 操纵手柄写操作；点像素选中 |
| ED5 | mstudio（`editors`） | 历史浏览；回放编辑（裁剪、重排、说明、节奏）；导出 | — | L | 编辑后的回放成片，与页面内播放逐帧相同 |
| ED6 | mstudio、magent | 批注：带地址的记录与讨论串，由审阅关闭；内容不是指令 | — | M | 批注随地址移动；带指令样文字的批注以数据到达 |
| ED7 | mstudio（`editors`） | 控制台、日志与追踪 | — | S | 与 `log` 的答复一致 |
| ED8 | mstudio（`editors`） | 运行模式 | — | M | 区域里运行的应用可被 Agent 观察 |
| ED9 | mstudio（插件） | 矢量绘制：钢笔、形状、节点编辑、布尔 | ML2、ED3 | L | 每个工具的操作与撤销；界面与 hanim 两个领域 |
| ED10 | mstudio | 编辑器的读屏读回与中英文界面 | — | S | 无障碍与语言的用例 |
| DS1 | mstudio（`modules/plugins/animation`） | 动画设计器：在已有的时间线设计器（`animation.timeline`）上加曲线、关键帧与属性 | ED1、ED2 | M | 插件套件；Agent 实时修改它的视图 |
| DS2 | mstudio（`modules/plugins/machine`） | 状态机设计器（含输入面板与现场试运行） | OM3、HX6 | M | 插件套件；编辑转移后试运行的帧 |
| DS3 | mstudio（`modules/plugins/formula`） | 公式设计器：结构树与 LaTeX 源双向，按项预览，推导的编排 | ML3、HA9 | M | 改一项，源与预览随之改变 |
| DS4 | mstudio（`modules/plugins/scene`） | 三维设计器 | ED4 | M | 插件套件 |
| DS5 | mstudio（`modules/plugins/skeleton`） | 骨骼设计器（二维与三维）：骨骼、权重绘制、约束、片段 | HX7、HA8、ED4 | L | 插件套件；权重绘制一次一条历史 |
| WB1 | mstudio | 多窗口的工作台 | OM1 | M | 分离与归位后地址不变 |
| WB2 | mstudio | Web 版 | ML7 | L | 与桌面对照的用例；重载后历史仍在；页面端点的冷启动 |
| WB3 | mstudio | 按声明的领域激活 | ML6 | S | 打开声明了领域的项目时激活 |
| WB4 | mstudio | `mstudio pack`；插件与资产的安装（插件即带贡献的包） | ML6、ML8 | M | 干净目录里装好的插件先过套件再启用；清单签名可验证 |
| WB5 | mstudio | 尺寸包含与首次布局在工作台落地 | ML5、OM8 | S | 帧 CPU p99 的台账 |
| CO1 | mstudio | 远程协作的工作台：邀请、加入、远端在场、链路质量、离线分支；`mstudio relay`；命令行与 MCP 上同一组操作 | MK3、MK4、WB2 | M | 两台机器（或网络仿真）上的验收 19；不开界面走完一次协作；Chromium 里的 Web 版经 `wss` 加入 |
| CO2 | mstudio | 授予的编辑界面（范围、期限、预算）；代为审批进入审批队列；策略的修改 | MK4、MK6、MK7 | S | 验收 20 |
| CO3 | mstudio | 活动面板里的哈希链验证；导出事实簿 | MK5 | S | 验收 21 |
| PL1 | mstudio | 外部服务档的宿主（`mcpplibs.os` 的 `process` 与 `ipc`） | ML19 | L | 崩溃隔离；超限的进程被结束；不可信内容以数据到达；各平台的限制状态入平台表 |
| PL2 | mstudio（`cli`） | `mstudio connect` | — | S | 经它配置的客户端通过冷启动任务 |
| PL3 | mstudio | 角色在工作台中的选择与显示 | MK8 | S | 参与者面板 |
| PL4 | mstudio | 插件目录；五个以上按角色与档位的示例插件 | WB4 | M | 每个示例过套件 |
| PL5 | meng（领域插件） | 由[世界方案](2026-12-21-meng-world-design.md)的 WO1–WO16 取代（D-394） | — | — | 见世界方案 §12 |
| AS1 | mstudio（`assets`） | 导入的调度：SVG、Lottie、glTF | HX1、HX3 | M | 两次导入同一内容哈希；来源与许可可查 |
| AS2 | mstudio（`assets`） | 导入设置的编辑；按平台派生 | AS1 | M | 派生按输入哈希缓存 |
| AS3 | mstudio（`assets`） | 资产侧面：引用与被引用 | MK1 | S | 浏览器与侧面一致 |
| AS4 | mstudio（`assets`） | 导入的调度：音频（附节拍与起音的标记）、视频 | AS1、ML13 | S | 标记进入时间线；两次导入同一内容哈希 |
| AS5 | mstudio（`assets`）、magent | 历史的保留策略；资产块的回收（可预演，回收是一条事实） | MK1 | M | 被保留的历史引用的块一个不少；回收后各条保留的历史仍逐字节还原 |

### 5.8 证据（EV）

| 任务 | 仓库（包） | 内容 | 依赖 | 大小 | 完成的证据 |
|---|---|---|---|---|---|
| EV1 | mui（评估） | 冷启动的并排：同一任务在 Rive、Figma、Unity、Roblox 的 Agent，Manim、Remotion 的技能（D-369 的规则） | PL2 | M | 成功率、步数、时长入台账，或写明测不了的口径 |
| EV2 | hanim、mrender | C6 用真实的 Lottie 文件；基准的 Lottie 写出改用 `mlibs.lottie` | MR4、HX1 | S | 台账；`owner` 的 `until` 清掉一格 |
| EV3 | hanim（`hanim.rhi`） | GPU 批量形变在 RTX 4080 上 | — | S | 台账由 `unverified` 变为有数 |
| EV4 | hanim（`hanim.scene`） | 三维的确定性与寻址耗时，对照 three.js 的 `AnimationMixer` 与 Blender | — | S | 台账 |
| EV5 | mui（评估） | 编辑到上屏、多 Agent 的应用时延对照 Figma、Rive（进程外截帧） | — | M | 台账，或写明测不了的口径 |
| EV6 | mstudio、site | 演出的具名并排（AG3）；宣传片同路与 `eval animate`（AG4） | — | M | AG3、AG4 两行完成 |
| EV7 | mlibs、hanim | 200 个公式的语料并排；与 Manim 的动画耗时 10 段 | ML3 | S | 声明台账 |
| EV8 | hanim | 同一交互场景对照 Rive 的运行时：每帧耗时、确定性、体积 | HA1 | S | 台账 |

合计 119 个任务，约 225 个检查点：EG 11、HA 21、HX 11、MR 11、ML 46、MW 9、SD 4、OM 18、MK 17、ED 22、DS 12、WB 10、CO 4、PL 10、AS 8、EV 11。mlibs 一线最重（46，加 mwrap 的 9），因为通用能力按 D-357 先下沉到这里，所用的库按 D-376 补入集合包。

大小是估计，没有校准。切片 1 结束后，用它实际的检查点数与估计的比值校准整张表并重写合计；比值再大，调整的也只是次序与切片的长度，不是范围（D-356）。

**切片 1 的校准（2026-12-21）。** 切片 1 的 17 个任务估计 31 个检查点，实际 19 个（主会话 11、线 A 5、线 B 3；mwrap 的三个包装合在一个拉取请求里，算一个），比值 0.61：一个检查点承载一项完整的能力（AGENTS §6），估计按步数计，实际按能力计。整张表按此重写为约 138 个检查点（主会话约 70、线 A 约 40、线 B 约 28）；范围与次序不变。另有四个后续切片的任务在切片 1 内由线 A 提前做完（ML16、ML4、ML2，以及切片 2 的 ML9 正在做），关键路径上的基础先行（D-381）照此继续。HA1 的第二步（骨骼的状态机改用 `hanim.machine`）随 HA7 一并做，`owner` 表里那一格的 `until` 届时清掉。

## 6. 依赖图

```
mlibs     ML12 ─► HA1 ─► HA2 ─► OM7          ML1 ─► HA3          ML13 ─► AS4
          ML10 ─► HX1 ─► HX2、HX5            ML11 ─► HX3 ─► AS1   ML3 ─► HA9 ─► DS3
          ML2 ─► ED9     ML16 ─► HA8     ML17 ─► OM4             ML4 ─► HX4        ML15 ─► HX5
          SD1 ─► ML5 ─► OM8 ─► WB5           ML6 ─► WB3、WB4   ML7 ─► WB2 ─► CO1
          ML18 ─► ML9；ML8、ML9 ─► MK3 ─► CO1                  ML8 ─► MK4、MK5、WB4
          ML14 ─► MK5 ─► CO3                 ML19 ─► PL1
mwrap     MW1 ─► ML11、ML20   MW2 ─► ML2   MW3 ─► ML16   MW4 ─► ML13   MW5、MW6 ─► ML9   MW7 ─► MW8 ─► ML8   MW9 ─► ML4
mrender   MR2 ─► HA7 ─► HX7 ─► DS5           MR3 ─► HA4        MR5 ─► HA5 ─► HX1、HX7
          MR6 ─► OM4 ─► ED4 ─► DS4、DS5      MR4 ─► EV2(+HX1)  MR1
hanim     HA1 ─► HX6 ─► DS2(+OM3)；HA1 ─► EV8                  HA8 ─► DS5
omui      OM1 ─► WB1 ─► SD3                  OM2 ─► ED1 ─► DS1(+ED2)       OM5 ─► ED3 ─► ED9
magent    MK1 ─► MK2 ─► MK3                  MK1 ─► AS3、AS5、PL5   SD2 ─► MK4、MK6、MK7 ─► CO2
          MK8 ─► PL3
mstudio   AS1 ─► AS2、AS4    WB4 ─► PL4 ─► SD3    PL2 ─► EV1        EG1 ─► EG4
```

- **关键路径。**
  - 远程协作：{ML18、MW5、MW6 → ML9；MW7 → MW8 → ML8} → MK3 → CO1。它另依赖 MK1 → MK2（离线分支要经合并合入）与 SD2 → MK4。ML8 与 ML9 互不依赖，可以并行。
  - 多窗口：OM1 → WB1。
  - 两条路径的头都不在别的任务之后，所以由先行线从切片 1 起做（§7），不留到用它的切片。
- **在本仓库之外的等待。** ML7、ML18、ML19 是 `mcpplibs.os` 的上游 PR，SD1、SD2、SD3 是标准仓库的 PR，MW 是集合包的 PR。它们各有设计、CI 与合入的流程（os 与标准还有发布），所以都排在用它的任务之前一个切片以上。
- **互不等待的线**（包不相交）：
  - 基础库（ML，内部多数互不依赖）；
  - mrender（MR）；
  - hanim（HA、HX，依赖 ML12、ML10、ML11 到达）；
  - omui 的组件（OM2–OM6）；
  - magent（MK）；
  - mstudio 的编辑器与设计器（ED、DS）。

## 7. 推进顺序

功能沿切片纵向推进。每个切片结束时有能演示、能无头验证的结果，并切出一次到各仓库（自下而上：mlibs → mrender → hanim → omui → magent → mstudio）。

- **三条线**（D-374、D-381、D-385）。各在自己的 worktree，包不相交；先行线比用到它的切片早一个切片以上。
  - 主会话：mstudio、magent、hanim 的交互与互操作（HA1–HA3、HX1–HX4、HX6、HX7）、每个切片的集成。
  - 线 A：mwrap、`mcpplibs.os`、mlibs、mrender；后期接页面运行时与工程的收尾。
  - 线 B：omui 的组件与宿主；之后接 hanim 的引擎任务（HA4–HA9）、外部服务档、meng 的领域插件与证据。
- **份额。** 主会话 115 个检查点（51%），线 A 66 个，线 B 44 个。
- **接口。** 内核的接口在切片 3（MK1）与切片 5（MK3 的会话）各定一次，以减少跨层接口改动。

| 切片 | 主会话 | 线 A | 线 B | 结束时能做到 |
|---|---|---|---|---|
| 0 收口 | EG1、EG2、EG3、EG7、EG8 | MW1、MW5、MW6、MR5 | OM2 | 第四轮矩阵与十二个仓库的 CI 全绿；lint `owner` 守住归属 |
| 1 交互 | ML12、HA1、HA2、ML1、HA3、OM7、OM3、HX6、DS2、EV8 | MW2、MW3、MW9、ML18、ML10 | OM5、OM6 | 一台状态机在通用编辑器与状态机设计器里被人与 Agent 编辑，任意时刻寻址 |
| 2 制作 | ED1、ED2、DS1、ED3、ED7、ED10 | ML9、ML11、ML4、MR2、MR6、ML17 | OM1、HA5 | 曲线、关键帧、直接操作与命令面板；动画设计器；WebSocket 只剩一处实现 |
| 3 互操作 | HX1、HX2、HX3、HX4、MK1、AS1、AS2、AS3 | MW4、MW7、MW8、ML8、MR3、ML2、ML16、MR4 | OM4、HA7 | Lottie 与 SVG 进出；资产侧面；多窗口的宿主 |
| 4 二维 | HX7、ED9、MK2、EV2、SD2 | ML3、MR1、ML14、ML13 | HA4、HA8 | 二维骨骼的文档与矢量工具；运动模糊；C6 领先 |
| 5 三维 | ED4、DS4、DS5、MK6、MK7、MK3（开始） | ML20、ML19、SD1、ML5 | HA9、HA6、EV3、EV4 | 三维视口与设计器；骨骼设计器 |
| 6 公式、声音与会话 | DS3、EV7、AS4、MK3（完成）、MK4、MK5、ED5 | ML6、ML7、ML15 | PL1、OM8 | 公式设计器；对齐到节拍的动画；Noise 通道上的会话与身份；回放编辑 |
| 7 工作台 | WB5、WB3、WB1、ED6、ED8、EG4、WB2；世界方案的 WO1、WO2、WO6、WO7 | HX5、EG6 | EV5、AS5 | 多窗口的工作台、批注、运行模式；Web 版；页面运行时；来源与写回、结构表、座位 |
| 8 协作与分发 | CO1、CO2、CO3、MK8、PL3、PL2、WB4；WO3、WO4、WO5、WO8 | EG5 | — | 两台机器上的协作；授予的范围、期限与预算；带签名的哈希链；连接器与打包 |
| 9 世界 | WO9–WO16（世界方案 §12.3） | — | — | NPC、玩家、开发者在同一个世界里；后果与试玩 |
| 10 生态与收尾 | PL4、SD3、EV6 | mwrap 的发布（§12.4） | EV1 | 插件目录；各项并排入台账；九个库进入索引；最终的矩阵与 32 条验收的对账（§12.6） |

- **切片 0 不挡切片 1。** 先行线从切片 0 起做；主会话的切片 1 不以矩阵转绿为前置（D-248）。EG2 里原因未明的红灯（Web 上 `omui.lang.js` 停住）与切片 1 并行查。
- **节点。** 切出每个切片做一次（推送只触发 lint）。矩阵只在四个节点发起：切片 0、3、6、10 结束时（切片 9 由世界方案插入，D-397），每个节点以两轮为限（D-248）。
- **校准。** 切片 1 结束后校准任务的大小（§5）。
- **资源。** 三条线的构建合计不超过本机的 90%，各给 `--jobs`；磁盘见 §11.2。

## 8. 验收（机械可查）

1. **状态机。** 同一输入序列重放两次，帧逐位相同；可寻址到运行中的任意时刻；打断时速度连续；骨骼的状态机与通用的状态机是同一实现，内核是 `mlibs.statechart`。
2. **绑定。** 输入的变化在下一个安全点上屏；双向绑定往返相同。
3. **弧线转动。** 匹配部件到转动中心的距离在误差内保持不变。
4. **运动模糊。** 与解析解在误差内；两次逐位相同；GPU 与 CPU 一致；样本数受预算约束。
5. **Lottie 读写。** `mlibs.lottie` 对社区语料读取、写出再读取后模型相等。hanim 导入后，在采样时刻与 ThorVG 的像素差在阈值内的比例入台账；每个不支持项被拒绝并带 JSON 指针。
6. **Lottie 导出。** 往返后采样状态相同；ThorVG 播放导出的文件，与 hanim 的差在阈值内。
7. **SVG 与动图。** `mlibs.svg` 对 resvg 测试集静态子集读出的值与参考一致；hanim 映射后的像素比对；APNG 与无损 WebP 的帧与求值逐字节相同；GIF 解码后与调色后的帧逐字节相同，调色两次相同。
8. **二维骨骼。** IK 在误差内到达目标；蒙皮全程采样；结果确定。
9. **三维骨骼。** 混合空间连续；惯性过渡一阶连续；落脚锁定；动作匹配结果确定且在预算内。
10. **公式。**
    - 覆盖：KaTeX 支持表的覆盖 ≥ 95%（清单文件）。
    - 精度：200 个以上公式与 XeTeX 的平均差 ≤ 0.02 em、最大 ≤ 0.05 em。
    - 往返：MathML Core 往返相同。
    - 动画：结构形变只动变化的项。
11. **变形目标。** CPU 与 GPU 差 ≤ 1/255；Khronos 的样例模型与参考一致。
12. **部件与编辑器。** 每个部件有用例、离屏图像、键盘操作与读屏读回；每个手势是一条历史，撤销后逐字节相同；真实窗口（屏幕 2）上按压、悬停、焦点、拖拽各态的图像，取值来自主题令牌。
13. **直接操作。** 一次拖动一条历史；吸附到参考线；拖动中 Agent 的写带 `retry_after`。
14. **三维视口。** 手柄的拖动是一次操作；点像素选中对象；开发机上帧 p99 ≤ 8.3 ms（D-187，真实 GPU，`HDMI-0`）。
15. **设计器。** 五个设计器各通过 `mstudio.plugin.cts`；每个由 Agent 在开发模式里修改其视图，下一帧生效。
16. **回放编辑。** 裁剪、重排、加说明后的成片与页面内的播放逐帧相同。
17. **多窗口。** 一个进程两个窗口，各自一棵语义树，Agent 按窗口寻址；分离与归位后地址不变；每个窗口帧 p99 ≤ 8.3 ms；Linux（X11 与 Wayland）、macOS、Windows 各有平台表的一格。
18. **Web 版。** 工作台与编辑器在 Chromium 中可用（Firefox 与 WebKit 的状态记入平台表）；编辑下一帧上屏；重载后已落盘的历史与资产仍在，未落盘的部分在界面上有显示；不装技能的 Agent 凭页面端点完成冷启动任务。
19. **远程协作。**
    - 并发：两台机器（或网络仿真下的两个进程）按属性并发编辑，在场与认领可见，各自撤销。
    - 续连：断开后凭游标续上；离线分支经结构化合并合入。
    - 中继：经中继时中继看不到明文。
    - 数据：应用时延 p99 入台账。
    - Web：Chromium 里的 Web 版经 `wss` 加入一台桌面的权威。
    - 无头：邀请、加入、编辑与验证不开界面走完。
20. **认证与授予。** 伪造、过期、重发与撤销之后的请求被拒并带出路；握手时权威的公钥与邀请不符则失败；地址范围之外的写与超出预算的请求被拒；代为审批的事实带委派链；策略的修改是带签名的事实。
21. **哈希链。** 篡改任一条事实，验证能查出；权威改写历史后，参与者凭自己保留的链头查出。
22. **结构化合并。** 两条分支改同一节点的不同属性时干净合并；改同一属性时按地址列为冲突，并给出解决的操作。
23. **外部服务档。** 插件进程崩溃后工作台继续运行；超出用量的进程被结束；各平台对文件与网络的限制状态记入平台表；带指令样文字的内容以数据到达。
24. **连接器。** `mstudio connect` 配置的客户端通过冷启动任务。
25. **打包与分发。** 打包的插件在干净目录里安装后先通过套件再启用；清单的签名可验证；资产按平台派生；不再被保留的历史引用的资产块回收后，保留的历史仍逐字节还原。
26. **布局。** 旁边的文字变长时，大纲的测量次数为 0；首次布局每节点 ≤ 2 次。
27. **证据。** 报告 §2、§3 中每一格“领先、持平、落后”都在台账里有对应的一行（EV1–EV8）。
28. **一处实现与第三方。** lint `owner` 在全组织为 0，表里没有 `until`：WebSocket、HTTP 的解析、SVG 与 Lottie 的解析、状态机、哈希链、FFT 各只有一个拥有者；lint `thirdparty` 为 0：所用的第三方库都经 mwrap 的模块，九个补充的库已发布并进入索引，本仓库与各仓库的清单里没有暂存的项目索引。
29. **工程。** lint 0；新包按 D-327 的布局；README 的“Agent 面”先于实现写好；十二个仓库的 CI 全绿。
30. **双视角。** §2 的每项能力在所属的操作目录里有一个任务，Agent 不开界面完成它；目录的文字（入门、任务、拒绝时的出路）进契约 CTS；带界面的各项另有真实窗口上的验收。
31. **预算。**
    - 每个新包有 `tests/bench` 的预算、追踪段与日志类别；状态机的推进与绑定在每帧路径上零分配。
    - 新依赖带来的可执行文件与 Web 下载的增量入体积预算；不用远程协作的应用不链接 `mlibs.crypto` 与 `mlibs.http`。
    - D-247 的十二项不因本方案变差。
32. **平台表。** 每项新能力在 `docs/release.platforms.xdef.json` 里四个一级平台各有一格（实机、软件、未验证、不支持之一），没有空格；预览级的五项在一级平台没有红灯。

## 9. 已定事项（按推荐，2026-12-21）

| # | 事项 | 决定 | 理由 |
|---|---|---|---|
| 1 | meng 的适配与 D-256（“meng 在 0.1.0 只做验证与收口”） | 节拍与起音的分析改归 `mlibs.signal`，不再是 meng 的事；世界与实体的领域插件（PL5）作为 D-256 的限定例外（D-370） | 信号分析与领域无关，按 D-357 本就属于 mlibs。领域插件只是在已有状态上实现 `design@1`，不给引擎加新能力，D-256 防止的“开新能力”不受影响。D-337 规定领域插件随领域走，放到别处会违反单一归属；没有它，通用编辑器面向引擎的那一半无从验证 |
| 2 | 远程协作的加密与传输 | WebSocket 上的 `Noise_XX_25519_ChaChaPoly_SHA256`；经 mwrap 的 noise-c 与 libsodium，包成 `mlibs.crypto`；签名用 Ed25519；权威自身是服务端，`mstudio relay` 由使用者自己运行；不运营托管服务 | 握手与原语都用成熟的库，不自己写密码协议（D-376）；mbedTLS 没有 Noise 的实现，也没有 Ed25519，所以只用它做浏览器要的 TLS（D-379）。Noise 以密钥相互认证，正合“身份是密钥”，不需要证书体系；局域网、自签与点对点都能用。经中继时内容端到端加密。浏览器外层用自带的 `wss`，内层同一份 Noise，桌面与 Web 一致。Ed25519 的签名本身是确定的，审计可以重放验证。托管服务是对外的运营，另行决定 |
| 3 | 页面运行时包是否发布到 npm | 做与测都在本方案内（`npm pack` 出的包在干净目录里安装后运行）；对外发布另定 | 发布到公共注册表不可撤回（名字与版本永久占用），属于对外动作；0.1.0 的终点是达到发布水平，对外发布是之后单独的决定（D-256） |
| 4 | hanim 仓库是否迁入 `meng-engine` 组织 | 留在 `Sunrisepeak/hanim`；列车与合入的手工步骤由工具自动化（EG5） | 包名是 `sunrisepeak.hanim.*`（D-292），以仓库的所有者为命名空间，迁移会让所有消费者改依赖；已有的历史与标签 `legacy-2024` 在原处。手工步骤是工具对组织之外的仓库缺少凭据，属于工具的缺口，在工具里补 |
| 5 | 对闭源产品的并排 | 用免费档或已有的账号，遵守服务条款，结果只作内部证据；测不了的写明口径，不算领先（D-369） | D-135 要求并排，但不能编造。免费渠道已经存在（Rive 的 Agent 对免费档开放、Roblox Studio 免费、Unity 有试用），费用可控。有些条款限制公开基准结果，所以只作内部证据，条款允许时再对外引用 |
| 6 | 子 Agent 的数量 | 至多两个，各在自己的 worktree 里接不相交的线（§7）；资源合计仍受 90% 上限约束 | AGENTS §7 允许两个；本方案有十条线，多数包不相交。一个的上限属于已结束的 2026-12-20 目标；两条线把基础与组件提前做完，主会话做每个切片的集成与 magent 的线 |
| 7 | 标注目标 | 状态机、Lottie 导入、曲线编辑、多窗口、Web 版五项在验收时达到预览级；其余新包从实验级开始，各写毕业条件（D-199） | 这五项是人直接使用、用来判断产品的能力，预览级要求“在写明的范围内完整”。其余的能力随消费者成熟，过早标高会锁住接口 |

## 10. 决定

| 编号 | 决定 |
|---|---|
| D-356 | 不延期：本方案所列各项全部进入当前范围；取代 D-335 的“其余归 0.2”与 D-350 中授权的地址范围、远端读取两项顺延；外部约束（mcpp#1111）只跟踪，门不变 |
| D-357 | 归属：交互与时间归 hanim；编辑与工作台归 mstudio；可复用的界面部件归 omui 的组件库；绘制归 mrender；会话、历史、授权与审计归 magent；规范的增补经 openmui、openas 的 PR；与领域无关、体量足以独立的能力先作为 mlibs 的独立包（以后按毕业规则拆仓库），领域的映射与组合留在领域；mstudio 只组合 |
| D-358 | 状态机的内核是 `mlibs.statechart`（层次、并行、带类型的输入与条件、事件；运行是输入时间线的纯函数；不引入表达式语言）；hanim 在其上提供动画状态机（feature `machine`，`machine@1`）与绑定；骨骼的状态机是它的用法；omui 与 meng 把各自的状态接到输入上 |
| D-359 | Lottie 与 SVG 是导入导出格式：模型、读取、写出与校验在 `mlibs.lottie`、`mlibs.svg`；映射到 hanim 对象是 `hanim.visual` 的 feature `lottie`、`svg`；不支持项以带 JSON 指针的拒绝说明；以 ThorVG 为对照；SVG 的 XML 经 mwrap 的 pugixml、语义自己实现；文字留在模型里，塑形由映射的调用方注入（D-377）；`mrender.vector.svg` 仍是显示列表的写出 |
| D-360 | 运动模糊由 hanim 在快门区间内按时间精确采样、mrender 累积，不用速度缓冲近似；弧线转动基于 `mlibs.math` 的二维极分解 |
| D-361 | 二维骨骼与网格属于 `hanim.skeleton`，与三维共用通道、片段、混合与压缩；IK 留在骨骼（出现骨骼之外的使用者时下沉到 `mlibs.math`）；动作匹配的最近邻在 `mlibs.geom`；纹理网格的绘制归 mrender；不读取 Spine 的专有格式 |
| D-362 | 曲线、节点图、三维视口、直接操作、命令面板与键位是 omui 的组件（前四个各成一包，命令面板与键位是 `omui.ui.base` 的 feature），应用与 mstudio 共用；mstudio 只把它们组合成编辑器类型 |
| D-363 | 专门的设计器一律是插件（`modules/plugins/<名>`），通过 `mstudio.plugin.cts`，至少一个由 Agent 实时设计；通用编辑器已有的能力不复制进设计器 |
| D-364 | 多窗口归 omui 的宿主；`workbench@1` 增加窗口；Web 版与桌面同一份代码，存储经 `mcpplibs.os` 的 OPFS |
| D-365 | 远程协作：一个权威不变，权威自身是服务端；通道是 WebSocket 上的 `Noise_XX_25519_ChaChaPoly_SHA256`，由 `mlibs.crypto` 经 mwrap 的 noise-c 与 libsodium 提供；身份是 Ed25519 密钥，请求带签名；凭游标续连，离线编辑成分支、经结构化合并合入；事实簿用 `mlibs.hash` 的哈希链；`mstudio relay` 由使用者自己运行，不运营托管服务 |
| D-366 | 授予的地址范围与期限、代为审批的执行者作为 openas 的增补（补丁版本）；mstudio 不另设授权模型 |
| D-367 | 外部服务档是独立进程，只说设计服务与操作，经 `mcpplibs.os` 的 `process` 启动、`ipc` 通信，崩溃隔离、用量受限（硬上限与受限启动是 os 的增补）；连接器是服务插件；角色是 magent 的数据种类 `role@1` |
| D-368 | 导入器各归其格式的拥有者（SVG 与 Lottie 的模型归 mlibs、映射归 `hanim.visual`，glTF 归 `mrender.asset`，音视频的解码归 meng 的媒体内核，节拍与起音归 `mlibs.signal`）；`mstudio.assets` 只调度、记录来源与许可；插件是带贡献的 mcpp 包，不另设插件注册表；分发清单复用 `mlibs.delivery`，签名用 `mlibs.crypto` |
| D-369 | 报告中每个“领先、持平、落后”在台账有一行；闭源产品用免费档或已有账号、按其服务条款对照，结果只作内部证据，测不了的写明口径，不算领先 |
| D-370 | 世界与实体的领域插件（PL5）作为 D-256 的限定例外进入本方案：它在 meng 已有的状态上实现 `design@1`，不给引擎加新能力；由 D-394 取代：[世界方案](2026-12-21-meng-world-design.md) |
| D-371 | 一处实现：同一能力在组织的各仓库里只有一处实现；lint `owner` 以能力、拥有者与识别特征的表检查（扩展 `math`、`hash`、`motion`），表随仓库表导出；首批收敛 omui 开发工具的 WebSocket 与骨骼的状态机 |
| D-372 | 页面运行时包的做与测在本方案内，对外发布到 npm 另定 |
| D-373 | hanim 留在 `Sunrisepeak/hanim`，包名 `sunrisepeak.hanim.*` 不变（D-292）；列车与合入对组织之外的仓库由工具自动化 |
| D-374 | 子 Agent 至多两个，各在自己的 worktree 里接不相交的线（线 A：mwrap、os、mlibs 与 mrender；线 B：omui 的组件，之后 hanim 的引擎任务、外部服务档与证据），资源合计受 90% 上限约束 |
| D-375 | 标注目标：状态机、Lottie 导入、曲线编辑、多窗口、Web 版在验收时达到预览级；其余新包从实验级开始，各写毕业条件 |
| D-376 | 第三方库经 mwrap：有合适且许可允许的库就用，一律以 mwrap 的模块使用，集合包没有的按 mwrap 的流程补入（本方案九个：pugixml、Clipper2、nanoflann、pocketfft、llhttp、wslay、libsodium、noise-c、giflib；逐个合入，收尾时一次发布，D-384）；只有许可不允许、与单一归属冲突或形状不合时才自己实现，理由写在 §3.3 |
| D-377 | 分层：新的 mlibs 包都在 `modules/base`；`mlibs.statechart` 只用标准库（JSON 的读取是 feature），hanim 的核心在 feature `machine` 下依赖它；格式的模型（`mlibs.lottie`、`mlibs.svg`）不依赖 `mlibs.text`，文字作为数据留在模型里，塑形由映射的调用方注入；`mlibs.http` 独立成包的理由是 utils 这一层只许标准库 |
| D-378 | `mcpplibs.os` 的三项上游增补：Web 的持久存储（单线程下写在后面落到 OPFS）、非回环的 TCP 监听与连接、进程的用量上限与受限启动；按 os 的流程（先设计，再 PR、CI、合入、发布） |
| D-379 | 浏览器参与协作：`mlibs.http` 的 feature `tls` 经 mbedTLS 提供监听与连接的 TLS，证书由使用者提供；内容的保密与认证仍由 Noise 承担；Web 版只发起连接（加入方，或经中继作权威） |
| D-380 | 信任与审计的细节：私钥存系统的钥匙串；签名覆盖握手的哈希与序号；邀请是权威签名的授予，带权威的公钥，绑定一把密钥或一次性口令；撤销是立即生效的事实；策略的主人是创建工作区的密钥，改策略可以授予；链头由权威签名，参与者保留并核对；授予带预算 |
| D-381 | 推进：关键路径上的基础任务由两条先行线提前一个切片以上做完；任务的大小在切片 1 后校准一次；已知的重复在 `owner` 的表里带 `until`；矩阵只在切片 0、3、6、9 四个节点发起 |
| D-382 | 本方案的各项在 0.1.0 之内，发布门不变；每项主要能力按三级次序写明最强者、独有的做法、组合与基线（§4.13）；每项能力有无头的目录任务、基准预算与平台表的一格 |
| D-383 | 上游已归档或久未更新的库（Clipper2、wslay、noise-c）固定版本，源码在集合包，缺陷由 wrap 的补丁修，各写退路与重启条件；Lottie 以 Lottie Animation Community 的规范为基线，规范之外的特性另行标明；历史的保留策略与资产块的回收进入本方案（AS5） |
| D-384 | mwrap 的补充（2026-12-21 定）：每个库一个 PR，按 mwrap 的规范加入集合包，CI 通过、代码质量没有问题即合入；九个在收尾时随集合包的一个版本一次发布到 mcpp-index；在那之前本仓库与切出的仓库经钉到提交的项目索引引用，收尾时换回发布的版本。这是 AGENTS §5“上游先发布，再引用”对这九个库的限期例外 |
| D-385 | 实施：三条线的分工按 §7（主会话 51%）；提供方任务的第一步先合入接口，使用方照它写；大任务按 §12.3 分步，每步一个检查点；检查点的完成条件按 §12.5；本方案与对比报告只留在系统元仓库 |
| D-386 | 设计的补充：状态机的输入时间线带检查点与保留时长；运动模糊默认只在导出时开，实时按帧预算取样本数；Lottie 导出时表达不了的部分可以烘焙；权威的移交是策略的主人签名的一条事实；只有成为事实的请求签名 |

## 11. 多视角 review（第四版，2026-12-21）

### 11.1 发现与处理

每项发现都对照代码、上游仓库或规范核对过；处理已并入正文。

| # | 视角 | 发现 | 处理 |
|---|---|---|---|
| 1 | 架构与分层 | `hanim.visual` 在 gfx 层；`mlibs.svg` 依赖 content 层的 `mlibs.text` 时，feature `svg` 成为向上的依赖（lint `layering`） | 格式的模型不依赖 `mlibs.text`：文字留在模型里，塑形由调用方注入；三个格式与信号的包放 `modules/base`（D-377） |
| 2 | 架构与分层 | hanim 核心的依赖只许 math、utils、memory、geom（AGENTS §3）；状态机带来新的依赖 | 内核只用标准库；核心在 feature `machine` 下依赖它，AGENTS §3 与闭包规则随 HA1 更新 |
| 3 | 架构与分层 | `machine@1` 与内核里状态机的结构由谁拥有没有写 | 内核拥有类型与读取，不拥有种类；`machine@1` 归 hanim（§4.1） |
| 4 | 归属与复用 | `mlibs.http` 独立成包的理由写的是“体量”；实际上 utils 这一层只许标准库，而 HTTP 的帧已在那里、是自己写的 | 理由改写；现有的帧由 llhttp 取代，使用者一起迁（§3.1） |
| 5 | 归属与复用 | 重复实现的审计只查了 WebSocket 与状态机 | 补查 XML、FFT、签名、TLS、HTTP 与 gongfu 的 `Mode`，结果写在 §4.11 |
| 6 | 归属与复用 | 五个新的组件包与“能合的都合”（D-99、D-194） | 命令面板进 `omui.ui.base` 的 feature；其余四个各写成立的理由 |
| 7 | 平台 | `mcpplibs.os` 的 `net` 只有本机回环，远程协作的收发无从做起 | ML18（缺口 77） |
| 8 | 平台 | 外部服务档写“由 mpal 启动”，mpal 没有启动；os 的 `process` 不能设上限 | PL1 改用 os 的 `process` 与 `ipc`；ML19（缺口 78） |
| 9 | 平台 | 多窗口在 Wayland 与 macOS 上的差异没有验证的条目 | OM1 的证据加平台表（缺口 80） |
| 10 | Web | Web 的构建是单线程；OPFS 的同步读写只在 worker 里 | 写在后面落到 OPFS，落盘的状态可见（§4.7、ML7） |
| 11 | Web | OPFS 要求安全上下文，页面在 `https` 下只能连 `wss`；原文写“没有成员需要 TLS” | `mlibs.http` 的 feature `tls`（mbedTLS，缺口 79，D-379） |
| 12 | Web | 浏览器不能监听，Web 版作不了直连的权威 | 写明：作加入方，或经中继作权威 |
| 13 | 安全 | 邀请怎样建立信任、重放、私钥存放、撤销都没有写 | §4.8（D-380） |
| 14 | 安全 | 只有哈希链时，权威可以整条重算 | 链头签名，参与者保留并核对（MK5） |
| 15 | 安全 | “先过套件再启用”不是安全边界；中继没有滥用的上限 | 信任档位写进 §4.10；中继的房间号与上限写进 §4.8 |
| 16 | 范围与不延期 | 编辑器底座方案列为 0.2 的两项漏了：授予上的预算、多人时策略的归属 | 缺口 81、82；SD2、MK4、MK6、CO2 |
| 17 | 范围与不延期 | 底座方案 §22 的“资产块的回收”没有列入 | 缺口 83；AS5 |
| 18 | 范围与不延期 | 与 0.1.0 的发布门、D-190 的关系没有写 | §1 第 8 条（D-382） |
| 19 | 先求超越 | 只有状态机与运动模糊按三级次序写了（AGENTS §2.10） | §4.13，十五项 |
| 20 | 事实核对 | Lottie 的规范只收录已批准的子集；原文写成“1.0 的完整模型”，并把文字与表达式算在内 | 以规范为基线，规范之外的另行标明（§4.3、ML10） |
| 21 | 事实核对 | Clipper2 的上游已归档，wslay 与 noise-c 久未更新 | 固定版本，退路写在 §11.2（D-383） |
| 22 | 事实核对 | 缺口 5 标为“待核对” | 核对了：修剪路径、重复器、蒙版、范围选择都没有；改为“缺失”，HA5 依赖 MR5 |
| 23 | 排期与可行性 | 两条关键路径排在十个切片的第七与第八个 | 基础先行，三条线（§7，D-381） |
| 24 | 排期与可行性 | HX6、AS1 各跨两个切片；ML2、ML3 各含互不相关的几件事 | 拆出 HX7、AS4、ML16、ML17、ML20 |
| 25 | 排期与可行性 | lint `owner` 在切片 0 要求为 0，而 WebSocket 的收敛在 ML9 | 表里的 `until`（§4.11） |
| 26 | 排期与可行性 | 大小没有校准；每个切片切出一次却没有写矩阵的次数 | 切片 1 后校准；矩阵四个节点 |
| 27 | 验收 | “在阈值内”没有数；GIF 的一条查不了 | 跨实现的对照是台账的数、只收紧；门是精确的部分（§4.12）；GIF 改为逐字节 |
| 28 | Agent 原生、体验与预算 | 无头的路径、目录的任务、人的体验、基准与体积的预算、平台表都没有成条 | 验收 30、31、32；验收 12 加真实窗口 |
| 29 | 标准 | openas 的增补写成一个 PR | 一次增补一个 PR（AGENTS §3） |

### 11.2 风险与退路

| 风险 | 对策 | 退路与重启条件 |
|---|---|---|
| Clipper2 的上游已归档，缺陷没有上游修 | 固定最后一个发布；源码在集合包；wrap 的补丁 | 出现补丁修不了、影响结果的缺陷时，在 `mlibs.geom` 里实现多边形的扫描线布尔 |
| noise-c 久未更新：安全通告没有人处理，Web 的构建未经验证 | 只开 XX 一个模式与 libsodium 后端；公开的测试向量进测试 | wrap 的 Web 构建或向量不过，或出现未修的通告时，在 `mlibs.crypto:noise` 里按规范在 libsodium 的原语上实现 XX，由同一批向量检查 |
| wslay 久未更新（协议已定型，面小） | Autobahn 的子集与畸形输入的用例 | 帧自己实现，以 `cdp.cppm` 现有的客户端帧为起点 |
| os 的三项上游、标准的 PR 与集合包的 PR 不在本仓库手里 | 排在用它的任务之前一个切片以上；ML18 从切片 1 开始 | 只调整次序：依赖它的任务后移，别的线照常 |
| Web 上页面关闭时未落盘的写会丢 | 写在后面；界面显示未落盘；页面隐藏时尽力写完 | 线程构建或同步句柄在主线程可用时，改为同步落盘 |
| 真实的 Lottie 文件大量用到规范之外的特性与表达式，导入被拒的比例高 | 逐项拒绝并带出路；被拒的比例与原因在语料上实测，入台账 | 表达式不求值是定下的；其余按出现的次数补 |
| LaTeX 覆盖 95% 与 0.05 em 的工作量被低估 | 按清单逐项推进；先查 0.310 em 的根因 | 只调整次序 |
| 闭源产品的并排受条款或资格限制（Figma 的画布 Agent 要 beta 资格） | D-369 的规则 | 写明口径，这一项不算领先 |
| 新依赖让可执行文件与 Web 下载变大（红 197 还开着） | 依赖都在 feature 后面；增量入体积预算（验收 31） | — |
| 四个 worktree 各有构建目录，磁盘只剩约 30 GB | 先行线用 `--profile ci`（约五分之一大小）；每个任务合回后执行 `mcpp clean --stale`；验证用的 worktree 复用 | 可用空间低于 10 GB 时暂停一条先行线；不在构建中回收缓存 |
| 约 225 个检查点的估计没有校准 | 切片 1 后校准；先行线分担 | 只调整次序与切片的长度（D-356） |
| `workbench@1` 增加窗口等格式的变化 | 只做增补 | 非增补的改动经 `xdef migrate` |

### 11.3 第二轮（第五版，2026-12-21）

| # | 视角 | 发现 | 处理 |
|---|---|---|---|
| 1 | 排期 | 主会话承担 64% 的检查点，线 B 只有 9%；切片 8、9 两条先行线空着 | 线 B 接 hanim 的引擎任务、领域插件与证据，线 A 接页面运行时与工程的收尾；主会话降到 51%（§7） |
| 2 | 排期 | EV2 与它依赖的 MR4 在同一切片的两条线上；PL1 与 ML19 同样 | EV2 后移一个切片；ML19 前移；脚本核对过：没有跨线的同切片依赖 |
| 3 | 排期 | 切片 0 里原因未明的红灯会挡住后面的全部 | 切片 0 不挡切片 1；先行线从切片 0 起做 |
| 4 | 实施 | 17 个大任务没有分步，一个检查点做什么不清楚 | §12.3，每个四步 |
| 5 | 实施 | 跨线的依赖只有任务号，没有交接的规则 | 接口先行；交接点列表（§12.2） |
| 6 | 实施 | 完成条件散在各行的“证据”里，没有统一的一份 | §12.5 |
| 7 | 实施 | 119 个任务各占一行，STATUS 写不下 | 各项目的 STATUS 分担；一个切片结束后它的行合并成一行（§12.5） |
| 8 | 上游 | mwrap 逐批发布，每批都要走标签、镜像与索引 | 逐个合入、收尾一次发布；之前经钉到提交的项目索引引用（D-384，§12.4） |
| 9 | 上游 | 内核新增的侧面与请求要有第二个使用者（magent 的规则），没有写 | §12.7 |
| 10 | 资源 | 四个 worktree 的磁盘占用 | §11.2 加一行 |
| 11 | 保密 | 方案引用内部的记录与编号，没有写它不出系统元仓库，也没有写对外的 PR 怎样措辞 | §1 第 10 条、§12.8；核对过导出表与两份文档 |
| 12 | 设计：状态机 | “输入时间线的纯函数”要求记下全部输入，长时间运行时无限增长 | 检查点与保留时长（§4.1） |
| 13 | 设计：运动模糊 | 每帧的开销随样本数成倍增加，实时达不到帧率下限 | 默认只在导出时开；实时按预算，不够时降到 1（§4.2） |
| 14 | 设计：Lottie 导出 | 程序是时间的函数，Lottie 是关键帧，只写“能表达的子集”没有出路 | 可以烘焙成逐帧关键帧，体积的增长报出（§4.3） |
| 15 | 设计：协作 | 权威离线之后怎么办没有写；每个请求都签名没有界定 | 离线分支加移交的事实；只有成为事实的请求签名（§4.8） |
| 16 | 设计：协作 | 浏览器只认受信任的证书，局域网里的 Web 加入方实际要经中继 | 写进已知局限（§4.8） |

## 12. 实施拆分与任务依赖（D-384、D-385）

任务、依赖与切片在 §5、§6、§7；这一节写怎样做：线的规矩、交接、大任务的分步、上游的流程、完成条件与收尾。

### 12.1 三条线的规矩

| 线 | 范围（仓库与包） | 不碰 |
|---|---|---|
| 主会话 | mstudio 全部；magent；hanim 的核心（状态机、绑定、弧线转动）、`hanim.visual` 的映射、`hanim.studio`；每个切片的集成；系统元仓库的工具与记录 | 线 A、线 B 当期在做的包 |
| 线 A | mwrap、`mcpplibs.os` 的上游 PR；mlibs 的各包；mrender；后期的页面运行时（HX5）、列车与探针（EG5、EG6） | omui、mstudio、magent |
| 线 B | omui 的组件与宿主（OM1、OM2、OM4–OM6、OM8）；之后 `hanim.skeleton`、`hanim.math` 与核心里的快门、修剪路径、标记轨道（HA4–HA9）；外部服务档的宿主（PL1）；meng 的领域插件（PL5）；资产块的回收（AS5）；证据 | 主会话当期在做的 hanim 核心与 mstudio 的编辑器 |

- **不相交按包算。** 同一个仓库里的两条线不同时改同一个包。线 B 接 hanim 的引擎任务是在切片 2 之后，主会话那时已离开 hanim 的核心。
- **交代。** 给子 Agent 的交代写明：它的范围、当期别的线正在改的共享库及其拥有者（免得同一能力做两遍）、它依赖的接口在哪个提交、完成条件（§12.5）。
- **合回。** 每个任务结束时变基到分支头，跑它触及的包与直接消费者，lint 为 0，然后合回；不攒到切片末尾。
- **验证。** 主会话另有一个验证用的 worktree 做长时间的构建与节点前的预检，一次构建结束前不改它的代码。

### 12.2 跨线的交接点

**接口先行。** 提供方任务的第一步是接口：模块的导出声明、README 的“Agent 面”与一条能编过的最小用例，先合回。使用方从这一步起照接口写，不等实现做完。接口之后要改时，提供方连同直接消费者一起改、一起编。

| 提供方（线，切片） | 使用方（线，切片） | 交接的东西 |
|---|---|---|
| MR5（A，0） | HA5（B，2） | 蒙版的绘制命令 |
| OM2、OM5、OM6（B，0–1） | ED1、ED3（主，2） | 曲线、直接操作、命令面板三个部件 |
| ML10（A，1）、HA5（B，2） | HX1、HX2（主，3） | Lottie 的模型；修剪路径、重复器、蒙版 |
| ML11、ML4（A，2） | HX3、HX4（主，3） | SVG 的模型；GIF 的编码 |
| MR2（A，2） | HA7（B，3） | 二维纹理网格的绘制命令 |
| MR6、ML17（A，2） | OM4（B，3） | 视口的叠加；手柄的投影 |
| OM1（B，2） | WB1（主，7） | 多窗口的宿主 |
| ML18、ML9、ML8（A，1–3） | MK3、MK4、MK5（主，5–6） | 非回环的网络、WebSocket 与 TLS、Noise 与签名 |
| MR3、ML16（A，3） | HA4、HA8（B，4） | 子时刻帧的累积；N 维最近邻 |
| ML2（A，3）、OM4（B，3） | ED9（主，4）、ED4（主，5） | 二维布尔；三维视口 |
| HA7（B，3）、HA8（B，4） | HX7（主，4）、DS5（主，5） | 二维骨骼；骨骼的后续阶段 |
| ML3（A，4） | HA9（B，5）、DS3、EV7（主，6） | 公式的覆盖 |
| ML13（A，4）、HA6（B，5） | AS4（主，6） | 节拍与起音；标记轨道 |
| ML14（A，4） | MK5（主，6） | 哈希链 |
| ML19（A，5） | PL1（B，6） | 进程的用量上限与受限启动 |
| SD1、ML5（A，5） | OM8（B，6）、WB5（主，7） | 尺寸包含 |
| ML6、ML7（A，6） | WB3、WB2（主，7）、WB4（主，8） | 清单的领域；Web 的持久存储 |
| ML15（A，6） | HX5（A，7） | JS 接口的生成 |

### 12.3 大任务的分步

17 个大任务各四步，每步一个检查点；中等的任务两步：先是无头的能力与用例，再是接入与证据。

| 任务 | 第一步 | 第二步 | 第三步 | 第四步 |
|---|---|---|---|---|
| ML12 状态机内核 | 类型、扁平状态、输入与条件、无头推进与重放 | 层次与并行区域、事件、进入与退出的次序 | 输入时间线、检查点、寻址、保留时长 | JSON 读取（feature）、零分配与基准、README |
| ML10 Lottie | 模型的类型与规范子集的读取 | 写出与往返，不认识的字段保留 | 规范之外的特性，各自标明 | Schema 校验、语料、问题的指针 |
| ML11 SVG | XML 到元素树；形状、路径、变换 | 样式的层叠与继承 | 渐变、裁剪、遮罩、`use`、图片 | 文字作为数据；与 resvg 测试集子集对照 |
| ML9 HTTP 与 WebSocket | 独立成包，llhttp 解析，现有使用者迁入 | wslay 成帧，客户端与服务端，`cdp` 迁入 | 非回环的监听、背压、断线 | feature `tls`；Autobahn 的子集与畸形输入 |
| ML2 二维布尔 | 带标记的展平；并、差、交、异或；两种填充规则 | 曲线的恢复：交点处求参数并细化 | 偏移：连接与端头 | 退化输入、确定性、与 PathOps 的面积对照 |
| ML3 公式的覆盖 | 对 KaTeX 支持表的清单与缺口排序 | 环境：对齐、分情形、数组与各类矩阵 | 其余命令：文字、算符、颜色、括号、箭头、间距与字体 | 0.310 em 的根因与精度；200 个公式的并排 |
| OM1 多窗口 | 宿主持有多个窗口，各有设备与语义树 | 输入、焦点、无障碍与 Agent 端点按窗口 | 分离与归位、子窗口 | 各平台的验证与帧节奏，平台表 |
| OM4 三维视口 | 场景进视图；环绕、平移、缩放 | 点选与选中轮廓 | 操纵手柄成一次操作 | 键盘与读屏；帧率下限的实测 |
| HA7 二维骨骼 | 骨骼、插槽、附件、皮肤与姿势求值 | 带权重的网格与蒙皮 | 约束：IK、路径、变换 | 弹簧、确定性、全程采样 |
| HA8 骨骼的后续阶段 | 一维与二维的混合空间 | 惯性过渡 | IK 与落脚锁定 | 动作匹配：特征库、最近邻、预算 |
| MK1 四个侧面 | 差异与合并 | 空间 | 认领单位：时间区间、空间区域 | 资产；样例领域与套件 |
| MK3 远程会话 | 会话跑在 Noise 通道上，核对身份 | 订阅与写的转发，跨链路的服务质量 | 断开与凭游标续连 | 离线分支与合并、权威的移交；网络仿真的用例 |
| ED5 历史与回放 | 历史浏览：分支、提交、差异 | 回放的裁剪与重排 | 说明与节奏 | 导出成片，与页面内播放逐帧核对 |
| ED9 矢量绘制 | 形状工具与钢笔 | 节点编辑 | 布尔与偏移 | 界面与 hanim 两个领域的接入；撤销 |
| DS5 骨骼设计器 | 骨骼的建立与层级 | 权重绘制 | 约束与片段 | 三维部分；插件套件 |
| WB2 Web 版 | 工作台在 Web 宿主上运行，与桌面的对照用例 | 持久存储与落盘的状态 | 脚本插件在页面的引擎上 | 页面端点的冷启动；浏览器套件 |
| PL1 外部服务档 | 宿主启动并连上外部进程，只说设计服务与操作 | 崩溃隔离与重启 | 用量的读取与上限、受限启动 | 不可信内容以带来源的数据到达；套件 |

### 12.4 在本仓库之外的流程

**mwrap（D-384）。** 每个库一个 PR，四步：

1. 上游的发布包逐字节进 `upstreams/<库>`，记下地址、版本与 sha256；`compat.<库>` 的描述写在集合包自己的索引目录里，带头文件测试。
2. 模块单元进 `modules/<库>`；导出表由工具从头文件导出，不手写。
3. `include/mwrap/<库>`、模板、集合包的 feature 与目录表；许可文件随包部署。
4. CI 各行通过，自查清单通过，合入（squash）。

自查清单（“代码质量没有问题”的含义）：

- 导出表是导出的结果，与头文件一致；
- 补丁最少，每个写明理由；
- 许可与出处的文件齐全，描述里的许可与上游一致；
- 模板能生成、能构建、能运行；
- 要求确定的库（pocketfft）关闭浮点收缩，跨平台结果的哈希相同；
- 集合包不开这个 feature 时，别的库的构建与体积不变；
- PR 的文字只讲这个库，不提内部的方案与仓库。

**收尾前的引用。** 合入而未发布的 wrap，本仓库与切出的仓库经项目索引解析：清单的 `[indices]` 指向 mcpp-index 的一条暂存分支（主干加新增的描述，不进主干、不出索引产物），钉到提交。第一个 PR 合入时先验证这条路（本仓库与一个切出的仓库各解析一次）；走不通时改用它的一个分叉，做法相同。

**收尾时的发布**（切片 9，一次）：

1. 集合包打版本标签，发布包与它的 sha256；
2. GitCode 镜像，两处下载的 sha256 相同；
3. mcpp-index 的一个 PR：九个库的描述、消费者测试、许可的条目；各行通过后合入；
4. 本仓库与各仓库的清单去掉暂存的项目索引，钉换成发布的版本；`mcpp clean --stale`；
5. lint `thirdparty`、`licenses` 为 0（许可表与索引的描述一致）。

**`mcpplibs.os`**（ML7、ML18、ML19）。按它已有的流程：先写设计，再提 PR，CI 全绿，整个 PR 的 review，合入并发布补丁版本，本仓库再升钉。三项各一个 PR。

**标准仓库**（SD1、SD2、SD3）。一次增补一个小 PR，CI 通过后合入并打补丁版本的标签，子模块的指针随后更新；SD2 是四个 PR（地址范围、期限、预算、代为审批的执行者）。

### 12.5 检查点的完成条件与记录

一个检查点完成，指下面各条都有：

- 它触及的包与直接消费者的用例在本机通过（Linux x64；GPU 的包加 lavapipe 与真机各一次）；
- lint 为 0；
- 新包的 README 第一行的一句话定义与“Agent 面”先于实现写好，实验级的写“实验”一节；
- 有新能力时：目录里有一个不开界面能完成的任务；每帧路径上的有基准预算；
- 有对外的数字时：台账里有一行；
- 平台表里它的一格（没有实机的标“未验证”）。

记录：

- **提交。** 一个检查点一次提交，主题行不超过 100 个字符，正文写范围与证据。
- **STATUS。** 一个任务一行，记在所属项目的 STATUS（hanim、mstudio、omui 各记自己的，其余在系统的 STATUS）；一个切片结束后，它的各行合并成一行，带证据的指针。
- **节点。** 每个切片结束写一条节点记录（不超过 12 行，九个计数器），并做一次整体的自我 review，结论转成后面的检查点。
- **校准。** 切片 1 的节点记录里写估计与实际的比值。

### 12.6 节点、切出与收尾

- **每个切片结束：** 三条线合回；本机预检（lint、触及的成员、基准预算）；切出到各仓库（自下而上）；各仓库推送后的 lint 为 0。
- **四个矩阵节点**（切片 0、3、6、9）：先在本机预检，再发起一轮；红灯记入红灯清单，按根因成批修，只重跑受影响的行；两轮为限。
- **收尾**（切片 9 的最后），依次：
  1. mwrap 的发布与钉的换回（§12.4）；
  2. `owner` 的表里没有 `until`；
  3. 最终的矩阵；
  4. 32 条验收逐条对账，每条指向证据；
  5. 报告里每一格“领先、持平、落后”在台账有一行；
  6. 五项预览级的能力在一级平台没有红灯，其余新包的“实验”一节齐全；
  7. README、STATUS 与实现对齐。

### 12.7 内核新增的第二个使用者

magent 的规则是新增的原语要有第二个使用者与套件用例。

| 新增 | 第一个使用者 | 第二个使用者 |
|---|---|---|
| 差异与合并、空间、认领单位三个侧面（MK1） | hanim 的设计服务 | 界面领域；meng 的领域插件（PL5） |
| 资产侧面（MK1） | `mstudio.assets`（AS3） | hanim 的文档对资产的引用 |
| 结构化合并（MK2） | 工作区的分支合入 | 远程会话的离线分支（MK3） |
| 身份与签名（MK4） | 远程会话 | 分发清单的签名（WB4） |
| 哈希链（ML14、MK5） | 事实簿 | 资产清单；列车记录 |
| 授予的范围、期限与预算（MK6） | 邀请 | 连接器接入的 Agent（PL2） |
| `role@1`（MK8） | 工作台的参与者（PL3） | 示例插件里按角色的两个（PL4） |

### 12.8 保密与公开面

- **方案留在系统元仓库。** 本方案与对比报告只在 `.agents/docs`。导出表里 `.agents` 只映射到系统元仓库自己，切出的仓库拿不到这两份文档（2026-12-21 核对过）。
- **文档里没有私人信息。** 两份文档核对过：没有邮箱、本机路径、凭据与个人信息；出现的账号名只是公开仓库的地址（`Sunrisepeak/hanim`，D-373 要用）。
- **公开面的措辞。** 切出的仓库的提交、PR 与 README，以及向 mwrap、`mcpplibs.os`、标准仓库提的 PR，只讲那个仓库自己的事实：不提系统元仓库、它的地址与工具（D-319），不引用本方案的路径与内容，不带署名行。
- **对照的数据。** 与闭源产品对照的结果只作内部证据，记在系统元仓库的台账里（D-369）。
