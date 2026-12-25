# meng：设计

[English](design.md)

## 问题

为一个坐在窗口前的人造的游戏引擎，把自动化留到了最后：世界不能复制，规则按材料、按作品写成脚本，模拟在不同机器上结果不同，Agent 只能看着像素玩。meng 从另一端开始：世界是可以复制、可以重跑的数据；发生什么由对性质的规律决定；人和 Agent 有同样的动作和同样的观察手段。

## 模型

```text
应用与组合     meng · meng-inspector · meng.audition
游戏层         world · runtime · playtest · input · nav · ui ──▶ omui
               可无头运行；只有 ui 认识 omui
媒体内核       audio · video                 （可以使用 hanim）
hanim          （可以使用模拟内核）
模拟内核       matter · cellular · dynamics · field · particles
               不认识游戏层和 omui
基础           mlibs · magent · mrender
```

依赖只向下。模拟内核可以被 hanim 和 omui 使用。游戏层是界面之上的引擎：不依赖 omui 就能运行，`meng.ui` 是把游戏放进界面里显示和游玩的桥。每个像素归 mrender；窗口、输入设备和界面归 omui。

## 核心契约

| 契约 | 守住什么 | 在哪里 |
|---|---|---|
| 物质的参考步 | 一步的算术：每个载体给出同样的比特，否则就是错 | [meng.matter](../modules/kernel/matter/CONTRACT.md) |
| 载体一致性 | 格点或其他载体，每一步与参考比较 | [meng.matter.cts](../modules/kernel/matter/cts) |
| 整数元胞规则 | 描述字，以及 CPU 与设备按它算什么 | [meng.cellular](../modules/kernel/cellular/CONTRACT.md) |
| 刚体族 | 固定步长、稳定编号、保存、恢复与分支 | [meng.dynamics.cts](../modules/kernel/dynamics) |
| 一个游戏 | 纯数据状态、一步、校验和、玩家看到什么 | [meng.runtime](../modules/game/runtime) |
| Agent 主体 | 一份操作目录；观察、行动、步进、回退、分支；先判定权限 | `meng.agent` 与各包的 `*.ops.xdef.ts` |
| 采样时钟 | 一个样本听到哪个值 | [meng.audio.timeline](../modules/kernel/audio/timeline/CONTRACT.md) |

## 决定

**规律读性质，从不点名材料。** 规律用性质、通道和邻居说出何时变、变什么；材料只是一行数据。新材料凭它的行参与一切，新的世界法则也是数据。未采用：按材料写脚本，或一张"谁和谁反应"的表，后者随材料数的平方增长。

**权威状态是整数。** 物质与格点用无符号 32 位数和饱和求和；音频和视频是确定的混音与整数时间。设备上的结果只有与 CPU 逐位一致时才算权威。未采用：以浮点的设备模拟为真值，它因厂商和驱动而不同。

**世界是一个值。** 复制就是分叉；恢复再跑得到同样的比特。重放、回滚、Agent 的预演和设计者的备选，都是这一个性质。未采用：建在堆上的实体存储，它的快照要一块一块地复制。

**顶尖的独立求解器放在我们的契约之下。** 刚体用 Box2D 与 Jolt，导航用 Recast 与 Detour，经 `mwrap` 引入；契约（固定步长、稳定编号、保存、恢复、分支到同样的比特）是 meng 的，由套件检查。未采用：在现成求解器能通过的地方自研。

**游戏不需要界面就能运行。** 服务器、一千局的测试和 CI，步进的是和窗口里同一个游戏。未采用：由界面拥有游戏循环。

**Agent 是玩家，也是开发者。** 人能做的动作就是 Agent 能做的动作，在声明的等级下（反应时间、每秒动作数、可见范围）；主体的每个操作先经 openas 判定。分支让 Agent 在真正出手前先试一步。未采用：单独的特权机器人接口，或看截图玩。

## 边界

- 帧率数字在桌面独立显卡上测量；集成显卡与移动设备未验证（[status](status.md)）。
- 空气与粒子只在 CPU 上运行，网格较粗、单线程。
- 回滚网络代码没有传输层。
- 实验部分（作为载体的空气、作为物质的粒子、回滚、总入口、试听）在各自的 README 里写明目标与差距；没有预览或稳定的部分依赖它们。
