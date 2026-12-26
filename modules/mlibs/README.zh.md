# mlibs

与领域无关的通用库、纯抽象接口与通用工具链，在本体系每个引擎之下。

## 标志性特性

| 特性 | 标注 | 证据 |
|---|---|---|
| 各平台逐位一致的数学：fdlibm 与 splitmix64，不用融合乘加与 fast-math，位模式在扫描上钉住 | 稳定 | [math_test](../base/math/tests/math_test.cpp) |
| 不依赖任何工具的 TypeScript：类型抹成 JavaScript 而行列不变，声明数据每次求出同一份 JSON | 稳定 | [data_test](../base/ts/tests/data_test.cpp)、[strip_test](../base/ts/tests/strip_test.cpp) |
| Markdown：CommonMark 652/652 与 md4c 其余套件 156/156，与 md4c 逐字节一致；808 例写回后 807 例解析出同样的 HTML | 稳定 | [conformance_test](../content/markdown/tests/conformance_test.cpp) |
| “不支持”永远不算通过的一致性套件：有稳定编号与级别的用例，针对被测对象声明 | 稳定 | [cts_test](../base/cts/tests/cts_test.cpp) |

## 开始

依赖一个包（`mlibs.math = { git = "https://github.com/meng-engine/mlibs", rev = "…" }`，提交由版本列车给出）并导入：

<!-- code: ../base/math/tests/math_test.cpp#readme -->
```cpp
math::SplitMix64 rng{1234567};
const auto first = rng.next();                       // 6457827717110365317, Vigna's reference stream
const auto keyed = math::mix64(1234567);             // the same number from the key alone
const double unit = math::unit53(first);             // [0, 1), never 1
const double wave = math::det::sin(0.5);             // the same bits on every platform
```

## 目录

| 目录 | 内容 |
|---|---|
| `modules/` 下的 [base](../base)、[gfx](../gfx)、[content](../content) | 基础库（数据、数学、几何、步进、网络）；设备接口与着色器；文字、布局、Markdown、区域与语言 |
| [tools/devtools](../../tools/devtools)、[tests/features](../../tests/features) | 各仓库共用的工具 `mlibs-devtools`；由 feature 在两个模块分区间选一个 |
| [docs](docs) | [设计](docs/design.zh.md)、[包](docs/packages.md)、[状态](docs/status.md) |

## Agent 面

mlibs 没有自己的主体；Agent 内核是 [magent](https://github.com/meng-engine/magent) 的 `meng.agent`。`mlibs-devtools` 是命令行：退出码说明是否违反规则（`lint`）、失败是否是新的（`ci`，`--json` 为结构化输出）。

## 状态

除预览包（`compose`、`crypto`、`delivery`、`dynamics`、`http`、`lottie`、`project`、`schema`、`signal`、`statechart`、`svg`、`xdef` 工具）与实验包 `shape` 外均为稳定。平台与证据见 [docs/status.md](docs/status.md)。

### 已知局限

- **mtest 之外的测试辅助**（基础）：`mlibs.testing` 保留三个辅助，待 mtest 有等价物后删除。
- **工作区即项目**（基础）：`mlibs.project` 为预览级，模型在 0.1.x 内可能变化。

## 在系统中的位置

第 0 层：不依赖本体系任何部分，只依赖标准库与已发布的第三方库；各仓库都依赖它。[mpal](https://github.com/meng-engine/mpal) 与它并列，整个体系见 [meng](https://github.com/meng-engine/meng)。Apache-2.0（`LICENSE`）。
