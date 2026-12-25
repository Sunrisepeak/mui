# mlibs 设计

## 要解决的问题

每个引擎都需要同一套基础：跨机器一致的数学、错误带位置的数据、GPU 的契约、文字、时间、可重放的状态。引擎各留一份，彼此就对不上（位模式不同、错误形状不同、重放结果不同），还背着自己用不到的依赖。mlibs 把与领域无关的东西只放一份，引擎用什么拿什么。

## 模型

```text
content   text · layout · markdown · i18n                     依赖 base 与 gfx
gfx       rhi（设备接口及其一致性套件）· shader               依赖 base
base      数据 · 数学 · 几何 · 步进 · 格式 · 网络 · 工具支撑
utils     一个包里的若干小工具；只依赖标准库
          每个包只向下依赖（lint `layers`、`member-dag`）
```

其上是工具与测试：`tools/devtools`（各仓库共用的工具）与 `tests/features`。每个包一行见 [packages.md](packages.md)。

## 分组与准入

- **base** 不认识界面、图形与游戏。**gfx** 放纯抽象接口与通用工具链，后端是别的仓库的包。**content** 放文字及由它构成的东西。
- 按库或产品分包，不按文件。多一个包要有理由（依赖、平台、许可或构建阶段需要隔离），写在清单的 `separate` 里。
- **utils** 收与领域无关、很小、没有要隔离的第三方依赖、也不单独发布的工具；一旦有别人使用的完整 API 或需要自己的依赖，就独立成包。
- 库成为独立项目的条件：一句话定义、有证据的标志性特性、两个独立消费者、API v1 冻结、带任务的操作目录、一致性套件、文档与基准。

## 每个库都遵守的规则

- **模块**：不用宏，头文件只在 `native/` 分区。第三方库经模块包装使用，不用 GPL 与 AGPL。
- **错误是值**：`std::expected`，各领域的错误码是同一种形状（`mlibs.error`）：`domain.code`、哪里错了、出路。核心代码不用异常与 RTTI。
- **声明确定的地方确定**：`math`、`utils`、`geom`、`dynamics`、`layout`、`text`、`i18n` 不用 libm 超越函数、不用 fast-math、不做融合乘加（身份里的 `deterministic`）。
- **纯接口**：设备、文字整形器、图像解码器都是契约；提供者由程序的根安装（[compose.md](compose.md)）。
- **标注**：稳定在 0.1.x 内源码兼容；预览在声明范围内完整、接口可变；实验写明目标与差距。稳定包用到预览包要写在 `lower` 里。稳定包的导出面以 `api.omui.txt` 提交。

## 契约与归属

| 契约 | 包 | 由什么保证 |
|---|---|---|
| 处处同样的位 | `mlibs.math` | 测试里钉住的扫描 |
| 错误与时间的形状 | `mlibs.error`、`mlibs.time`（在 [utils](../../base/utils)） | `mlibs.cts` 的错误用例 |
| 一致性：通过、失败、不支持 | `mlibs.cts` | 各拥有者的套件 |
| GPU 设备、命令、校验 | `mlibs.rhi` | 每个后端运行 `mlibs.rhi.cts` |
| 着色器到设备描述 | `mlibs.shader` | 从 SPIR-V 读出绑定并核对约定 |
| 插槽、提供者、组合 | `mlibs.compose` | lint `compose`、插槽用例 |
| 声明数据：文件、快照、检查 | `mlibs.xdef`、`mlibs.ts` | `xdef check`、lint `data-format` |
| 步进、检查点、重放 | `mlibs.simulation` | [simulation 契约](../../base/simulation/CONTRACT.md) |
| 时间线上的状态机 | `mlibs.statechart` | 重放与分配测试 |

## 一致性

套件放在契约拥有者处，是一个“对给定对象声明用例”的函数，每个实现在自己的测试里运行它。用例有稳定编号和级别：S（语义）、A（逐位一致）、B（在声明的容差内）。“不支持”只由对象的能力决定，永远不算通过。运行器、筛选与报告都用 mtest 的。四个契约不归任何单一引擎，放在 [cts](../../base/cts)：准备（拒绝后引擎保持原状）、作为值的世界（同样的步同样的哈希；镜像、还原、分支）、错误码、插槽。

## 时间与状态

[simulation](../../base/simulation) 是固定步长的基底：时钟、检查点与输入、跳转、重放、回滚与分支。它不含求解器，模型就是可复制的状态加一个 `step`。[dynamics](../../base/dynamics) 是在它上面步进的通用求解核心。[statechart](statechart.md) 是第二个内核：它的时间连续，停留时间可能落在两帧之间，只记录变化。[pipeline](../../base/pipeline) 排定一帧的各阶段，并持有唯一的帧预算调节器，调节器的决定是一种输入，重放时照样放回。

## 决定

| 决定 | 理由 | 未采用 |
|---|---|---|
| 初等函数用 `math::det` 里的 fdlibm | 各平台 libm 末位不同，钉住的哈希与重放会失效 | 平台的 libm |
| 设备接口在这里，后端在别处 | 只录制或计算的程序不背图形库 | 带后端的包 |
| 提供者由根装到类型化插槽上 | 链接器丢掉没点名的部分；缺席与不支持是同一个状态 | 运行时按名字发现服务 |
| 声明数据是求值成规范 JSON 的 TypeScript | 一种带类型的编写语言；界面层以下只读 JSON | 自造格式；TOML |
| 套件建在 mtest 上，不自带运行器 | 一个运行器；“不支持”无法通过 | 各库自带运行器 |
| utils 编全部工具，不设每工具 feature | 每种成员选法一套 feature 会重编整个图（实测） | 每个工具一个 feature |
| 第三方库藏在模块包装后 | 头文件与宏不漏给使用者，许可只查一次 | 直接包含头文件 |

## 边界

- 第 0 层：只依赖标准库与已发布的第三方库，不依赖本体系其他仓库。
- lint 守住的闭包：`simulation` 与 `dynamics` 只链接标准库和 `utils`；`statechart` 另加 `expr`；`lottie` 另加 `json`；`text` 从不链接渲染器。
- 热路径在准备好后零分配（帧分配器、状态机、调节器）；关闭的追踪只花一次原子读。

## 专题

[组合](compose.md) · [声明数据](data.md) · [几何](geometry.md) · [HTTP、WebSocket 与 TLS](http.md) · [状态机](statechart.md) · [文字](text.md) · [声音分析](signal.md) · [工程与规则](project.md) · [仓库工具](devtools.md)
