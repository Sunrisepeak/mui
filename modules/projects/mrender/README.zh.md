# mrender

A general-purpose renderer whose CPU and GPU paths share one source, the Web among its targets, its pixels reviewable by agents.

CPU 与 GPU 同源、支持 Web 的通用渲染引擎，像素可供 Agent 审查。

![夜里的港口：灯下的码头、集装箱与一个球，由 CPU 参考画出](mesh/media/harbour.png)

## 标志性特性

| 特性 | 标注 | 证据 |
|---|---|---|
| 一份显示列表、一个确定的 CPU 参考，设备后端逐像素对照它；与图像本身相比，参考是 Skia、resvg 与它三者中最近的——描边比 resvg 近 3.5 倍，小图形近 5.5 倍 <!-- claim:mrender.exact-error --> | 稳定 | [一致性套件](cts)、[cpu_test](vector/tests/vector/cpu_test.cpp) |
| CPU 吞吐：开发机上填充、渐变与小图形领先 Skia 与 resvg（1.26–3.7 倍），描边与连接与 Skia 持平；CI 的 4 线程机器上描边落后（0.92 倍） <!-- claim:mrender.throughput --> | 稳定 | [raster_test](raster/tests/raster_test.cpp) |
| Web 上：一次提交以一段字节流越过 Wasm 边界，一次提交一次调用 | 稳定 | [wire_test](vector/tests/vector/wire_test.cpp) |
| 每个像素都能追溯到画它的东西：Agent 查询的主体（`frame.at`、`frame.capture`），也可读成 SVG | 稳定 | [frame](frame/README.md)、[svg_test](vector/tests/vector/svg_test.cpp) |

## 开始

```toml
[dependencies]
mrender.vector = { git = "https://github.com/meng-engine/mrender", rev = "…" }  # 列车记下的提交
```

一份显示列表由 CPU 参考按 1× 与 2× 画出，并查出某个像素是哪个节点画的：

<!-- code: vector/tests/vector/cpu_test.cpp#readme -->
```cpp
render::DisplayList dl;
card(dl);
expect(dl.balanced());
render::CpuRenderer cpu;
render::ImageStore images;
raster::Surface one(200, 140), two(400, 280);
auto report = cpu.render(dl, one, {&images, nullptr}, {.scale = 1, .object_ids = true, .background = geom::Color::hex(0xf1f5f9)});
expect(eq(report.commands, dl.size()));
expect(eq(cpu.object_at(100, 56, 200), std::uint32_t{2}), std::source_location::current());
```

## Agent 面

Agent 内核（`mlibs.agent`）的两个主体：帧（`frame.layers`、`frame.capture`、`frame.at`：一个像素回到它的层与对象的链；[目录](frame/frame.ops.xdef.ts)）与命令 `mrender`（`device.describe`、`effect.check`、`effect.preview`、`conformance.run`、`model.look`、`fidelity.run`；[目录](tool/mrender.ops.xdef.ts)，`mrender mcp`）。两者都回答 `describe`；完整的表：[frame](frame/README.md#agent-surface)、[tool](tool/README.md)。

## 包

二十个包，按组列出；每包一行并带标注的表在 [docs/packages.md](docs/packages.md)。

| 组 | 包 |
|---|---|
| 2D | [display](display)（显示列表的数据）、[raster](raster)（CPU 光栅器）、[vector](vector)（列表的 CPU 参考与 GPU 渲染器）、[text](text)、[effect](effect)（程序自己的 Slang 效果） |
| 帧 | [graph](graph)（共用纹理池上的各个 pass）、[frame](frame)（层的合成、截取，像素追溯到画它的东西） |
| 终端 | [cells](cells)（显示列表成为字符格） |
| 3D | [scene](scene)、[mesh](mesh) 与它的设备 pass、[particle](particle)、[asset](asset)（glTF 2.0） |
| 设备 | [rhi](rhi)（`mlibs.rhi` 的 SDL_GPU、WebGPU、WebGL2 后端）、[cts](cts)（渲染契约的套件） |
| 工具 | [tool](tool)（命令 `mrender`）、[tools](tools)（`mrender-devtools`） |

## 状态

标注：2D（光栅、矢量、文字、效果、帧、渲染图、后端）稳定；3D（场景、网格、glTF、粒子、精灵）预览；设备上金属度—粗糙度之外的材质为实验。平台：[docs/status.md](docs/status.md)。

### 已知局限

- **设备上金属度—粗糙度之外的材质**（基础）：透射与体积、清漆、光泽与各向异性的其余部分、文件自带的灯光与形变目标为实验，不对外声明。
- **Direct3D 12**（基础）：按契约实现，未验证；Windows 上经 Vulkan 用设备。
- **浏览器里设备上的 2D**（基础）：按契约实现，未验证：没有 CI 行在真机 GPU 的真浏览器里跑。

## 在系统里的位置

第 1 层。依赖 [mlibs](https://github.com/meng-engine/mlibs)（`mlibs.rhi`、`mlibs.shader`、`mlibs.text`、`mlibs.image`）。使用它的有 [hanim](https://github.com/Sunrisepeak/hanim)、[omui](https://github.com/meng-engine/omui)、[meng](https://github.com/meng-engine/meng) 与 [gongfu](https://github.com/meng-engine/gongfu)。整个系统是 [meng](https://github.com/meng-engine/meng)；一起构建的那组提交是 [mui](https://github.com/Sunrisepeak/mui) 里的列车。

## 许可

Apache-2.0（`LICENSE`）。
