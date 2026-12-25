# 收口清单

每个项目的收口清单（发布方案 §5.1，发布门第 3 条）：稳定与预览级过全部 10 项，实验级过带 ★ 的 4 项。每一格从仓库里读出，由仓库工具（mlibs.devtools）的 `closure` 命令生成，不要手改。✓ 通过，○ 欠着，例外 写明的例外，— 不要求。

| 项目 | 标注 | 1★ 定义与特性 | 2 API 复查 | 3 错误 | 4★ Agent 面 | 5 ops 与任务 | 6★ 测试 | 7 基准 | 8 并排对照 | 9 独立消费 | 10★ 已知局限 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| mlibs | stable | ○ | ✓ | ✓ | ✓ | ○ | ✓ | ✓ | ✓ | ○ | ○ |
| mrender | stable | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ○ | ✓ |
| hanim | stable | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ○ | ✓ |
| omui | stable | ✓ | ✓ | ✓ | ✓ | ✓ | 例外 | ✓ | ○ | ○ | ✓ |
| meng | stable | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ○ | ○ | ✓ |
| gongfu | experimental | ✓ | — | — | ✓ | — | ✓ | — | — | — | ✓ |
| meng | experimental | ✓ | — | — | ✓ | — | ✓ | — | — | — | ✓ |

通过 48 项，欠 10 项。

## 欠着的

- **mlibs**, 1 定义与特性: the line under the title is not one sentence (and 1 more)
- **mlibs**, 5 ops 与任务: no operation catalog (*.ops.xdef.ts)
- **mlibs**, 9 独立消费: probe features-consumer builds from paths; from published packages once RC3.1 publishes them
- **mlibs**, 10 已知局限: no Known limitations section
- **mrender**, 9 独立消费: probe hanim-play-consumer builds from paths; from published packages once RC3.1 publishes them
- **hanim**, 9 独立消费: no out-of-tree probe (tools/ci/*/mcpp.toml.in)
- **omui**, 8 并排对照: no claim in the ledger dated from 2026-11-15
- **omui**, 9 独立消费: probe omui-hanim-consumer builds from paths; from published packages once RC3.1 publishes them
- **meng**, 8 并排对照: no claim in the ledger dated from 2026-11-15
- **meng**, 9 独立消费: probe hanim-play-consumer builds from paths; from published packages once RC3.1 publishes them
