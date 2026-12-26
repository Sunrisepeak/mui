# Meng Studio

People and agents design one project together, an application, an animation, a film or a world, and the work itself plays back and becomes a film.

人和 Agent 一起设计同一个工程：应用、动画、影片或世界，做的过程可以重新播放并成为影片。

![One Dot 影片工程的窗口：镜头摆在画布上，右侧是所选对象的属性，三个 Agent 正在工作，各自标出所在的位置](media/window.webp)

1. **代码即一切，一切皆代码。** 界面、影片与声音，连它自己的状态栏，都是工程里的源码。手上拖动的结果写进同一份代码。
2. **现场设计，一处完成。** 正在运行的就是画布：改动在下一帧出现，状态保留。做的过程可以回放成影片。
3. **Agent 来做，你来评审。** Agent 直接写代码，各用各的名字。你看着它发生，标出要改的地方，作决定，随时撤回。

## 标志性特性

| 特性 | 标注 | 证据 |
|---|---|---|
| 应用即设计器：Agent 发 TypeScript 或操作，编辑在回答之后的下一帧上屏 | 预览 | [designer_test](modules/designer/tests/designer/designer_test.cpp) |
| 工程是同一种布局里的代码与数据，不论做什么，都由一条命令制成 | 预览 | [project_test](apps/mstudio/tests/cli/project_test.cpp)、[One Dot](examples/one-dot) |
| 人与多个 Agent 同时工作：每个动作在做的时候可见，经过判定，由作者撤回 | 预览 | [workbench_test](tests/workbench_test.cpp)、[acceptance_test](apps/mstudio/tests/cli/acceptance_test.cpp) |
| 工作成为影片：由记录重新播放，尺寸、主题与语言任选 | 预览 | [work-films](docs/work-films.md) |
| 每个编辑器都是插件：内建、脚本或独立进程，受声明的效果与预算约束 | 预览 | [plugins](modules/plugins/README.md)、[service_test](tests/service_test.cpp) |

## 开始

```sh
mstudio new hello                 # 一个影片工程，建好即可渲染
mstudio open --dir hello          # 它的窗口：给你，也给每个加入的 Agent
mstudio render --dir hello        # hello/out/film.webm：同样的代码得到同样的字节
mstudio agent call hello '{"op":"subjects"}' --actor agent:ada    # Agent 用自己的名字加入
```

## 布局

| 目录 | 内容 |
|---|---|
| [src](src) | 核心，不含界面：插件、布局、工作台与它的历史 |
| [modules](modules) | 编辑器、设计器、工程、资产、矢量、零件、脚本插件（[逐个说明](docs/packages.md)） |
| [apps](apps) | 命令 `mstudio`、网页版、开发播放器与开发宿主 |
| [docs](docs) | [设计](docs/design.zh.md)、工作台详解、命令 |
| [examples](examples)、[tools](tools) | 可以由此开始的工程；本仓库的检查 |

## 状态

预览；网页版与零件为实验（[docs/status.md](docs/status.md)）。第 5 层，依赖 [magent](https://github.com/meng-engine/magent)、[mrender](https://github.com/meng-engine/mrender)、[hanim](https://github.com/Sunrisepeak/hanim)、[omui](https://github.com/meng-engine/omui) 与 [meng](https://github.com/meng-engine/meng)。Agent 面与命令见[操作目录](apps/mstudio/mstudio.ops.xdef.ts)。Apache-2.0。
