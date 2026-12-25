# 设计

## 问题

系统的每个引擎都要画：界面、动画、游戏、看模型的视口。若各自绘制，同样的工作做几遍，画面在机器之间不一致，也没有人能说出某个像素是谁画的。把渲染放在一处：接收对内容的描述，给出处处相同、可以追溯来源的像素。

## 模型

```
 引擎与界面只描述内容，从不自己画
   绘制列表（2D）          场景与网格（3D）           效果（数据与 Slang）
          |                          |                              |
          +----------------------- 渲染图、纹理池 ------------------+
          |                                                          |
   CPU 参考（确定性）                               经 mlibs.rhi 的设备后端
          |                    逐像素对照                            |  （SDL_GPU、WebGPU、WebGL2）
          +------------------- 帧：图层合成、截取、像素追溯到来源
```

## 核心契约

| 契约 | 位置 |
|---|---|
| 绘制列表：一帧画什么，作为纯数据 | [src/display](../src/display)；[vector.md](vector.md) |
| CPU 光栅与矢量渲染器 | [src/raster](../src/raster)、[src/vector](../src/vector) |
| 渲染图 | `mrender.graph`；[render-graph.md](render-graph.md) |
| 设备接口与着色器 | [mlibs](https://github.com/meng-engine/mlibs) 的 `mlibs.rhi`、`mlibs.shader`；后端在 [modules/rhi](../modules/rhi) |
| 帧：合成、截取、来源 | `mrender.frame`；[它的 README](../modules/frame/README.md) |
| 场景与网格通道 | `mrender.scene`、`mrender.mesh`、`mrender.mesh.gpu`；[mesh.md](mesh.md)、[mesh-gpu.md](mesh-gpu.md) |
| 一致性套件 | `mrender.cts`、`mrender.mesh.gpu.cts` |

## 决定

| 决定 | 理由 | 没有采用 |
|---|---|---|
| CPU 路径是参考且先行；设备路径在测试里按写明的界限对照它 | 没有 GPU 也能核对画面，驱动无法悄悄改变它 | 以设备为真值；按驱动各存基准图 |
| CPU 与设备同源：构建时编译的 Slang 着色器，共享的算术 | 同一个公式写两遍会漂移 | 分开写着色器与 CPU 路径 |
| 一张渲染图、一个纹理池 | 2D 与 3D 共用设备、顺序与追踪 | 每个特性各自调度 |
| 设备只经 `mlibs.rhi`；后端由宿主注入 | 渲染器不需要窗口系统就能构建和测试 | 在后端之上写 SDL、WebGPU 或 WebGL |
| 像素保留来源 | Agent 与人都能问是谁画的 | 没有来源的画面 |
| 3D 通道按视图向每个形体要网格 | 缩放后边缘仍在，形体的部分名字不变 | 固定段数 |
| 不用 fast-math，不做浮点收缩；重画一帧不分配内存 | 各平台同样的字节，帧时间稳定 | |

## 边界

- 第 1 层，只依赖 mlibs。这里不引用 hanim、omui、meng 或 gongfu，测试也不引用。
- 渲染器只画交给它的东西。动画、布局、输入与权限属于调用方。
- 未验证的设备路径写在 [status.md](status.md)。
- 设备的软件光栅（lavapipe、SwiftShader）是一致性设备，不是性能设备。
