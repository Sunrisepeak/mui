# mrender

CPU 与 GPU 同源、支持 Web 的通用渲染引擎，像素可供 Agent 审查。

![夜里的港口：灯下的码头、集装箱与一个球，由 CPU 参考画出](modules/mesh/media/harbour.png)

## 标志性特性

| 特性 | 标注 | 证据 |
|---|---|---|
| **CPU 与 GPU 同源**：一个确定的 CPU 参考，设备后端逐像素对照它；Skia、resvg 与它三者中离图像本身最近（描边比 resvg 近 3.5 倍） <!-- claim:mrender.exact-error --> | 稳定 | [cts](modules/cts)、[cpu_test](tests/vector/cpu_test.cpp) |
| **CPU 上快**：填充、渐变与小图形是 Skia 与 resvg 的 1.26–3.7 倍；描边在开发机上与 Skia 持平，CI 的 4 线程机器上 0.92 倍 <!-- claim:mrender.throughput --> | 稳定 | [raster_test](tests/raster/raster_test.cpp) |
| **Web**：一次提交以一段字节流越过 Wasm 边界，一次调用 | 稳定 | [wire_test](tests/vector/wire_test.cpp) |
| **像素可供 Agent 审查**：每个像素都能追溯到画它的东西（`frame.at`），也可读成 SVG | 稳定 | [frame](modules/frame/README.md)、[svg_test](tests/vector/svg_test.cpp) |

## 开始

```toml
[dependencies]
mrender.vector = { git = "https://github.com/meng-engine/mrender", rev = "…" }  # 列车所记录的提交
```

## 包

| 分组 | 包 |
|---|---|
| 2D | [display](src/display)、[raster](src/raster)、[vector](src/vector)、[text](modules/text)、[effect](modules/effect) |
| 帧 | [graph](modules/graph)、[frame](modules/frame)、[film](modules/film)（由光组成的画面：逐个时刻曝光，再显影） |
| 终端、3D | [cells](modules/cells)；[scene](modules/scene)、[mesh](modules/mesh)、[particle](modules/particle)、[asset](modules/asset)（glTF 2.0） |
| 设备 | [rhi](modules/rhi)（SDL_GPU、WebGPU、WebGL2）、[cts](modules/cts)（渲染契约的套件） |
| 程序与工具 | [tool](apps/mrender)（命令 `mrender`）、[tools](tools)（`mrender-devtools`） |

每个包一行的列表：[docs/packages.md](docs/packages.md)。

## Agent 面

Agent 内核中的两个主体：帧（`frame.layers`、`frame.capture`、`frame.at`；[目录](modules/frame/frame.ops.xdef.ts)）与命令 `mrender`（`device.describe`、`effect.check`、`conformance.run`、`model.look`；[目录](apps/mrender/mrender.ops.xdef.ts)，`mrender mcp`）。

## 状态

2D 稳定；3D（场景、网格、glTF、粒子）预览；设备上金属度—粗糙度以外的材质为实验（[docs/status.md](docs/status.md)）。

### 已知局限

- **设备上金属度—粗糙度以外的材质**（基础）：透射、体积、光泽等为实验，不对外声明。
- **Direct3D 12**（基础）：按契约实现，未验证；Windows 上经 Vulkan 使用设备。
- **浏览器里设备上的 2D**（基础）：按契约实现，未在真实 GPU 上验证。

## 在系统中的位置

第 1 层，依赖 [mlibs](https://github.com/meng-engine/mlibs)；使用者有 [hanim](https://github.com/Sunrisepeak/hanim)、[omui](https://github.com/meng-engine/omui)、[meng](https://github.com/meng-engine/meng) 与 [gongfu](https://github.com/meng-engine/gongfu)。Apache-2.0。
