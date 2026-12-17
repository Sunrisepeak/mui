# mlibs

Domain-free libraries, pure abstract interfaces and the general toolchain under every engine of the system.

与领域无关的库、纯抽象接口，以及系统里每个引擎之下的通用工具链。

没有图：它是库与工具，不画任何东西。

## 标志性特性

| 特性 | 标注 | 证据 |
|---|---|---|
| 各平台位相同的数学：fdlibm 的初等函数与 splitmix64，不用融合乘加与 fast-math，位在一段扫描上固定 | 稳定 | [math_test](../base/math/tests/math_test.cpp) |
| 每个引擎之下的 Agent 内核：一个命名的本地端点、在所有者的安全点上服务的会话、任何 Agent 都能找到并查询的主体，以及对任何主体的历史与认领；八个原生性质是任何主体都能运行的用例 | 稳定 | [session_test](../base/agent/tests/session_test.cpp)、[契约的套件](../base/agent/cts) |
| 不装工具的 TypeScript：类型被抹成其下的 JavaScript（行列保留），声明的数据每次求值成同一份 JSON，沙箱里没有时钟、没有随机 | 稳定 | [data_test](../base/ts/tests/data_test.cpp)、[strip_test](../base/ts/tests/strip_test.cpp) |
| Markdown：CommonMark 652 个中的 652 个、md4c 其余套件 156 个中的 156 个，与 md4c 逐字节相同；把文档写回 Markdown 再解析得到同一份 HTML（808 个中的 807 个） | 稳定 | [conformance_test](../content/markdown/tests/conformance_test.cpp) |
| “不支持”永远不算通过的一致性套件：用例带稳定的编号与级别，对一个主体声明 | 稳定 | [cts_test](../base/cts/tests/cts_test.cpp) |

## 开始

```toml
[dependencies]
mlibs.math = { git = "https://github.com/meng-engine/mlibs", rev = "…" }  # 列车记下的提交；`import mlibs.math;`
```

一个各处位相同的函数，以及来自流或来自键的数：

<!-- code: ../base/math/tests/math_test.cpp#readme -->
```cpp
math::SplitMix64 rng{1234567};
const auto first = rng.next();                       // 6457827717110365317, Vigna's reference stream
const auto keyed = math::mix64(1234567);             // the same number from the key alone
const double unit = math::unit53(first);             // [0, 1), never 1
const double wave = math::det::sin(0.5);             // the same bits on every platform
```

## Agent 面

`mlibs.agent` 是每个主体的端点所用的内核，`mlibs.agent.cts` 是各主体的包运行的套件。mlibs 自己没有主体。`mlibs-devtools` 是没有操作目录的命令行：退出码说明有没有规则被破坏（`lint`）或有没有新的失败（`ci`），`ci --json` 是结构化的。契约：[modules/base/agent/CONTRACT.md](../base/agent/CONTRACT.md)。

## 包

二十七个库，按组列出；每包一行并带标注的表在 [docs/packages.md](docs/packages.md)。

| 组 | 包 |
|---|---|
| 基础（[modules/base](../base)） | [agent](../base/agent)、[control](../base/control)、[cts](../base/cts)、[compose](../base/compose)、[json](../base/json)、[ts](../base/ts)、[xdef](../base/xdef)、[project](../base/project)、[build](../base/build)、[delivery](../base/delivery)、[math](../base/math)、[geom](../base/geom)、[memory](../base/memory)、[pipeline](../base/pipeline)、[simulation](../base/simulation)、[dynamics](../base/dynamics)、[image](../base/image)、[unicode](../base/unicode)、[utils](../base/utils) |
| 设备（[modules/gfx](../gfx)） | [rhi](../gfx/rhi)（设备接口与它的套件）、[shader](../gfx/shader)（Slang 到设备着色器） |
| 内容（[modules/content](../content)） | [text](../content/text)、[layout](../content/layout)、[markdown](../content/markdown)、[i18n](../content/i18n) |
| 工具 | [devtools](../../tools/devtools)（`mlibs-devtools`，各仓库共用的工具）、[features](../../tests/features) |

## 状态

除 `mlibs.compose`、`mlibs.delivery`、`mlibs.dynamics`、`mlibs.project` 与 `xdef` 命令行工具为预览外，都是稳定。平台与带证据的标注：[docs/status.md](docs/status.md)。

### 已知局限

- **mtest 之外的测试辅助**（基础）：`mlibs.testing` 留着三个辅助，等 mtest 有了等价物再删。
- **作为项目的工作区**（基础）：`mlibs.project` 是预览，它的模型在 0.1.x 里可能变。

## 在系统里的位置

第 0 层：不依赖系统里的任何东西，只依赖标准库与已发布的第三方库。每个仓库都依赖它；它的工具 `mlibs.devtools` 是各仓库自己的工具的底座。[mpal](https://github.com/meng-engine/mpal) 在它旁边，不在它里面。整个系统是 [meng](https://github.com/meng-engine/meng)；一起构建的那组提交是 [mui](https://github.com/Sunrisepeak/mui) 里的列车。

## 许可

Apache-2.0（`LICENSE`）。
