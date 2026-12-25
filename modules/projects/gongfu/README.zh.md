# gongfu

A deterministic, rollback-ready fighting-game framework whose characters are data.

确定性、可回滚、角色即数据的格斗游戏框架。

## 标志性特性

| 特性 | 标注 | 证据 |
|---|---|---|
| 只用标准库的定点回滚内核：一万次随机深度的回滚逐字节重放一致，哈希在每个平台上钉住 | 实验 | [gongfu_test](tests/gongfu_test.cpp) |
| 角色与规则是数据，编译时每个问题都指明招式、字段、行与列 | 实验 | [rules_test](tests/rules_test.cpp) |
| 从对局里量出的对手与训练：机器人、帧表、帧优势、录制的陪练 | 实验 | [ai_test](tests/ai_test.cpp)、[training_test](tests/training_test.cpp) |
| 人与 Agent 无头地制作角色：烘焙判定框、总览图、两两对打检验平衡 | 实验 | [studio_test](apps/gongfu-studio/tests/studio_test.cpp) |

## 开始

依赖 `gongfu = { git = "https://github.com/meng-engine/gongfu", rev = "…" }`，再 `import gongfu;`。角色由 [showcase](https://github.com/meng-engine/showcase) 里的格斗作品画出。

## 布局

| 目录 | 内容 |
|---|---|
| [src](src)、[modules](modules/README.md)、[apps](apps/README.md) | 内核；`data`、`rules`、`present2d`；命令 `gongfu-studio` |
| [docs](docs/README.md)、[tools](tools/README.md) | [设计](docs/design.zh.md)（[English](docs/design.md)）、[框架](docs/framework.md)、[状态](docs/status.md)；`gongfu-devtools` |

## Agent 面

命令 `gongfu-studio` 是主体 `gongfu`（目录 [gongfu.ops.xdef.ts](apps/gongfu-studio/gongfu.ops.xdef.ts)）；`meng` 把它找作自己的 `gongfu` 工具包。对局作为 meng 运行时的游戏，由 Agent 在人的等级上玩。

## 状态

### 实验

- **目标**：达到最好水平的格斗框架（打击感、可读性与回滚与 Street Fighter 6 并排对照），角色即数据。
- **现在**：内核以定点数确定——一万次随机深度的回滚逐字节一致；角色从数据编译，诊断带行与列；七个角色在格斗作品里可用键盘、手柄或 Agent 玩，Agent 在人的等级上打完一局。
- **差距**：表现（必杀、打击感、界面）在并排对照中落后 SF6；只有 2D；Agent 作为远程回滚对手未做。
- **局限**：一个场地——两面墙之间的平地（`stage_width`），作品的六个舞台只是画面——且只有 2D；没有网络传输（meng.net 没有）。
- **升到预览的条件**：两个角色用发布的包打完一整局；Agent 在人的等级上打一局；对局契约在每个一级平台行上通过；与 SF6 的对照在打击感与可读性上持平。

### 已知局限

- **表现落后于最好的**（专用）：必杀、打击感与界面在并排对照中落后 Street Fighter 6。
- **只有 2D、一个场地**（专用）：只画 2D；舞台是两面墙之间的平地，不同的只是画面。
- **没有网络对战**（基础）：meng.net 没有传输，因此没有远程对手。

## 在系统里的位置

第 3 层，与 omui 并列：内核只用标准库；画面与 studio 用 [mlibs](https://github.com/meng-engine/mlibs)、[mrender](https://github.com/meng-engine/mrender) 与 [hanim](https://github.com/Sunrisepeak/hanim)。Apache-2.0。
