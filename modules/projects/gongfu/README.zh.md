# gongfu

A deterministic, rollback-ready fighting-game framework whose characters are data.

确定性、可回滚、角色即数据的格斗游戏框架。

还没有自己的图：它的角色由 [meng-engine/showcase](https://github.com/meng-engine/showcase) 里的格斗作品画出。

## 标志性特性

| 特性 | 标注 | 证据 |
|---|---|---|
| 只用标准库的定点回滚内核：一万次随机深度的回滚逐字节重放一致，整局的哈希在每个平台上钉住 | 实验 | [gongfu_test](tests/gongfu_test.cpp) |
| 角色与规则是数据，编译时每个问题都指明招式、字段、行与列 | 实验 | [rules_test](tests/rules_test.cpp) |
| 从对局里量出的对手与训练：机器人、帧表、帧优势、录制的陪练 | 实验 | [ai_test](tests/ai_test.cpp)、[training_test](tests/training_test.cpp) |
| 人与 Agent 无头地制作角色：烘焙判定框、总览图、两两对打检验平衡 | 实验 | [studio_test](apps/gongfu-studio/tests/studio_test.cpp) |

## 开始

```toml
[dependencies]
gongfu = { git = "https://github.com/meng-engine/gongfu", rev = "…" }  # 列车记下的提交；`import gongfu;`
```

一万帧随机输入，每帧回滚 1–10 帧再重放：每一帧的校验和都等于直接跑的那一遍：

<!-- code: tests/gongfu_test.cpp#rollback -->
```cpp
for (int i = 0; i < frames; ++i) {
    saved.push_back(rolled.state());
    rolled.tick(inputs[static_cast<std::size_t>(i)].first, inputs[static_cast<std::size_t>(i)].second);
    const int back = 1 + static_cast<int>(depth.next() % 10);
    if (back <= i + 1) {
        rolled.restore(saved[static_cast<std::size_t>(i + 1 - back)]);
        for (int j = i + 1 - back; j <= i; ++j) rolled.tick(inputs[static_cast<std::size_t>(j)].first, inputs[static_cast<std::size_t>(j)].second);
        ++rollbacks;
    }
    if (rolled.checksum() != hashes[static_cast<std::size_t>(i)]) ++mismatches;
}
expect(rollbacks >= 9990 && mismatches == 0) << std::format("{} rollbacks, {} frames differ", rollbacks, mismatches);
```

## Agent 面

命令 `gongfu-studio` 是工具内核之后的主体 `gongfu`：`fighter.bake`、`fighter.check`、`fighter.embed`、`fighter.sheet`、`roster.versus`；目录 [gongfu.ops.xdef.ts](apps/gongfu-studio/gongfu.ops.xdef.ts)，任务 [gongfu.ops.md](apps/gongfu-studio/src/catalog/gongfu.ops.md)，`gongfu-studio mcp`；`meng` 在运行时把它找作自己的 `gongfu` 工具包。对局作为 meng 运行时的游戏由 Agent 在人的等级上玩（格斗作品）。

## 包

| 包 | 标注 | 是什么 |
|---|---|---|
| `gongfu` | 实验 | 内核：以定点数一次一帧（1/60 秒）推进的对局，带回滚；训练与电脑对手是它的模块；只用标准库 |
| [gongfu.data](modules/data) | 实验 | 角色与规则是文件，读取时每个问题都在它的行与列；招式用数字键记法 |
| [gongfu.rules](modules/rules) | 实验 | 构建规则：程序的角色（外观与烘焙的受击框）作为模块分区带上；烘焙过期则构建失败 |
| [gongfu.present2d](modules/present2d) | 实验 | 2D 画出的对局：带矢量部件的骨骼、镜头、打击效果；状态的纯函数 |
| [gongfu.studio](apps/gongfu-studio) | 实验 | 制作角色：库与命令 `gongfu-studio` |
| [gongfu.devtools](tools) | 实验 | `gongfu-devtools`：本仓库的检查 |

深入：[docs/framework.md](docs/framework.md)。

## 状态

实验（D-199）：照样发布，顶级目标保留；meng 与 gongfu 的成员在 0.1.0 里只做验证与收口，不加新能力。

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

第 3 层，与 omui 并列：内核只用标准库；画面与 studio 用 [mlibs](https://github.com/meng-engine/mlibs)、[mrender](https://github.com/meng-engine/mrender) 与 [hanim](https://github.com/Sunrisepeak/hanim)。不依赖 meng 与 omui。使用它的是 [showcase](https://github.com/meng-engine/showcase) 里的格斗作品；[meng](https://github.com/meng-engine/meng) 的总入口能找到它的 studio。

## 许可

Apache-2.0（`LICENSE`）。
