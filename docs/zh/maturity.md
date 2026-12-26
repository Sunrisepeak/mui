# 成熟度

omui 0.1 的每个包都在 manifest 里带三种标注之一（`[package.metadata.openmui] maturity`；发布方案 §2.1，D-189）。标注是对包默认公开面的承诺；质量与接口稳定是它分别说明的两件事。

| 标注 | 质量 | 稳定性 | 对外声明 | 可以被谁依赖 |
|---|---|---|---|---|
| **稳定** | 发布的全部质量门（方案 §8） | 0.1.x 内源码兼容；规范层面的名字按规范版本 | 进声明台账 | 所有 |
| **预览** | 在声明的范围内，全部质量门——窄而完整 | 接口会变，变更逐条写进发布说明 | 进声明台账，范围写明 | 预览、实验的包与作品 |
| **实验** | 基本门：一级平台能构建，一条无头验证说明它成立，README 写明目标与差距 | 无 | 不进台账；列在[实验](experimental.md)页，写目标与差距 | 只有实验的包与作品 |

包内个别能力低于包的标注的，在项目的特性表里单独标出，并由 feature 隔开。lint `maturity` 检查每个库默认只依赖标注不低于自己的包。

## 按项目

| 项目 | 稳定 | 预览 | 实验 |
|---|---|---|---|
| omui | 29 | 9 | 1 |
| hanim | 3 | 6 | 2 |
| mrender | 10 | 12 | 0 |
| meng | 2 | 21 | 4 |
| gongfu | 0 | 0 | 6 |
| mlibs | 35 | 14 | 1 |
| 例子 | 11 | 0 | 0 |
| magent | 4 | 0 | 0 |
| 构建插件（mcpp） | 1 | 0 | 0 |
| mstudio | 2 | 13 | 3 |
| oweb | 0 | 5 | 0 |
| 作品（showcase） | 0 | 9 | 5 |
| 官网 | 0 | 2 | 0 |
| 仓库测试 | 7 | 2 | 0 |
| 仓库工具 | 1 | 0 | 0 |

### omui

| 包 | 目录 | 标注 |
|---|---|---|
| `omui.abi` | [modules/projects/omui/modules/abi](../../modules/projects/omui/modules/abi) | 稳定 |
| `omui.accessibility` | [modules/projects/omui/modules/accessibility](../../modules/projects/omui/modules/accessibility) | 稳定 |
| `omui.accessibility.bridge` | [modules/projects/omui/modules/accessibility/bridge](../../modules/projects/omui/modules/accessibility/bridge) | 稳定 |
| `omui.agent` | [modules/projects/omui/modules/agent](../../modules/projects/omui/modules/agent) | 稳定 |
| `omui.core` | [modules/projects/omui](../../modules/projects/omui) | 稳定 |
| `omui.sdk` | [modules/projects/omui/modules/sdk](../../modules/projects/omui/modules/sdk) | 稳定 |
| `omui.expr` | [modules/projects/omui/modules/expr](../../modules/projects/omui/modules/expr) | 稳定 |
| `omui.host.headless` | [modules/projects/omui/modules/host/headless](../../modules/projects/omui/modules/host/headless) | 稳定 |
| `omui.host.terminal` | [modules/projects/omui/modules/host/terminal](../../modules/projects/omui/modules/host/terminal) | 预览 |
| `omui.host.android` | [modules/projects/omui/modules/host/android](../../modules/projects/omui/modules/host/android) | 预览 |
| `omui.host.sdl3` | [modules/projects/omui/modules/host/sdl3](../../modules/projects/omui/modules/host/sdl3) | 稳定 |
| `omui.host.sdl3.gpu` | [modules/projects/omui/modules/host/sdl3/gpu](../../modules/projects/omui/modules/host/sdl3/gpu) | 稳定 |
| `omui.host.web` | [modules/projects/omui/modules/host/web](../../modules/projects/omui/modules/host/web) | 稳定 |
| `omui.native` | [modules/projects/omui/modules/native](../../modules/projects/omui/modules/native) | 稳定 |
| `omui.player` | [modules/projects/omui/modules/player](../../modules/projects/omui/modules/player) | 稳定 |
| `omui.player.cts` | [modules/projects/omui/modules/player/cts](../../modules/projects/omui/modules/player/cts) | 稳定 |
| `omui.reflect` | [modules/projects/omui/modules/reflect](../../modules/projects/omui/modules/reflect) | 实验 |
| `omui.theme` | [modules/projects/omui/modules/theme](../../modules/projects/omui/modules/theme) | 稳定 |
| `omui.viewdoc` | [modules/projects/omui/modules/viewdoc](../../modules/projects/omui/modules/viewdoc) | 稳定 |
| `omui.ui.base` | [modules/projects/omui/modules/components/base](../../modules/projects/omui/modules/components/base) | 稳定 |
| `omui.ui.canvas` | [modules/projects/omui/modules/components/canvas](../../modules/projects/omui/modules/components/canvas) | 稳定 |
| `omui.ui.curve` | [modules/projects/omui/modules/components/curve](../../modules/projects/omui/modules/components/curve) | 预览 |
| `omui.ui.graph` | [modules/projects/omui/modules/components/graph](../../modules/projects/omui/modules/components/graph) | 预览 |
| `omui.ui.viewport` | [modules/projects/omui/modules/components/viewport](../../modules/projects/omui/modules/components/viewport) | 预览 |
| `omui.ui.manipulate` | [modules/projects/omui/modules/components/manipulate](../../modules/projects/omui/modules/components/manipulate) | 预览 |
| `omui.ui.markdown` | [modules/projects/omui/modules/components/markdown](../../modules/projects/omui/modules/components/markdown) | 稳定 |
| `omui.ui.timeline` | [modules/projects/omui/modules/components/timeline](../../modules/projects/omui/modules/components/timeline) | 稳定 |
| `omui.lang` | [modules/projects/omui/modules/lang](../../modules/projects/omui/modules/lang) | 稳定 |
| `omui.lang.js` | [modules/projects/omui/modules/lang/js](../../modules/projects/omui/modules/lang/js) | 稳定 |
| `omui.lang.ts` | [modules/projects/omui/modules/lang/ts](../../modules/projects/omui/modules/lang/ts) | 稳定 |
| `omui.cli` | [modules/projects/omui/apps/omui](../../modules/projects/omui/apps/omui) | 稳定 |
| `omui.devtools` | [modules/projects/omui/tools/devtools](../../modules/projects/omui/tools/devtools) | 稳定 |
| `omui.gen` | [modules/projects/omui/apps/omui-gen](../../modules/projects/omui/apps/omui-gen) | 稳定 |
| `omui.mcp` | [modules/projects/omui/apps/omui-mcp](../../modules/projects/omui/apps/omui-mcp) | 稳定 |
| `omui.entry.player` | [modules/projects/omui/apps/omui-player](../../modules/projects/omui/apps/omui-player) | 稳定 |
| `omui.entry.launcher` | [modules/projects/omui/apps/omui-launch](../../modules/projects/omui/apps/omui-launch) | 预览 |
| `omui.cts` | [modules/projects/omui/modules/cts](../../modules/projects/omui/modules/cts) | 稳定 |
| `omui.gallery.markdown_wall` | [modules/projects/omui/apps/markdown-wall](../../modules/projects/omui/apps/markdown-wall) | 预览 |
| `omui.gallery.style_gallery` | [modules/projects/omui/apps/style-gallery](../../modules/projects/omui/apps/style-gallery) | 预览 |

### hanim

| 包 | 目录 | 标注 |
|---|---|---|
| `sunrisepeak.hanim` | [modules/projects/hanim](../../modules/projects/hanim) | 稳定 |
| `sunrisepeak.hanim.visual` | [modules/projects/hanim/modules/visual](../../modules/projects/hanim/modules/visual) | 稳定 |
| `sunrisepeak.hanim.document` | [modules/projects/hanim/modules/document](../../modules/projects/hanim/modules/document) | 预览 |
| `sunrisepeak.hanim.scene` | [modules/projects/hanim/modules/scene](../../modules/projects/hanim/modules/scene) | 实验 |
| `sunrisepeak.hanim.math` | [modules/projects/hanim/modules/math](../../modules/projects/hanim/modules/math) | 实验 |
| `sunrisepeak.hanim.rhi` | [modules/projects/hanim/modules/rhi](../../modules/projects/hanim/modules/rhi) | 预览 |
| `sunrisepeak.hanim.studio` | [modules/projects/hanim/apps/hanim](../../modules/projects/hanim/apps/hanim) | 预览 |
| `sunrisepeak.hanim.player` | [modules/projects/hanim/apps/player](../../modules/projects/hanim/apps/player) | 预览 |
| `sunrisepeak.hanim.skeleton` | [modules/projects/hanim/modules/skeleton](../../modules/projects/hanim/modules/skeleton) | 预览 |
| `sunrisepeak.hanim.skeleton.cts` | [modules/projects/hanim/modules/skeleton/cts](../../modules/projects/hanim/modules/skeleton/cts) | 预览 |
| `sunrisepeak.hanim.devtools` | [modules/projects/hanim/tools/devtools](../../modules/projects/hanim/tools/devtools) | 稳定 |

### mrender

| 包 | 目录 | 标注 |
|---|---|---|
| `mrender` | [modules/projects/mrender](../../modules/projects/mrender) | 稳定 |
| `mrender.text` | [modules/projects/mrender/modules/text](../../modules/projects/mrender/modules/text) | 稳定 |
| `mrender.graph` | [modules/projects/mrender/modules/graph](../../modules/projects/mrender/modules/graph) | 稳定 |
| `mrender.cts` | [modules/projects/mrender/modules/cts](../../modules/projects/mrender/modules/cts) | 稳定 |
| `mrender.cells` | [modules/projects/mrender/modules/cells](../../modules/projects/mrender/modules/cells) | 预览 |
| `mrender.film` | [modules/projects/mrender/modules/film](../../modules/projects/mrender/modules/film) | 预览 |
| `mrender.frame` | [modules/projects/mrender/modules/frame](../../modules/projects/mrender/modules/frame) | 稳定 |
| `mrender.scene` | [modules/projects/mrender/modules/scene](../../modules/projects/mrender/modules/scene) | 预览 |
| `mrender.mesh` | [modules/projects/mrender/modules/mesh](../../modules/projects/mrender/modules/mesh) | 预览 |
| `mrender.overlay` | [modules/projects/mrender/modules/overlay](../../modules/projects/mrender/modules/overlay) | 预览 |
| `mrender.overlay.gpu` | [modules/projects/mrender/modules/overlay/gpu](../../modules/projects/mrender/modules/overlay/gpu) | 预览 |
| `mrender.particle` | [modules/projects/mrender/modules/particle](../../modules/projects/mrender/modules/particle) | 预览 |
| `mrender.particle.gpu` | [modules/projects/mrender/modules/particle/gpu](../../modules/projects/mrender/modules/particle/gpu) | 预览 |
| `mrender.mesh.gpu` | [modules/projects/mrender/modules/mesh/gpu](../../modules/projects/mrender/modules/mesh/gpu) | 预览 |
| `mrender.mesh.gpu.cts` | [modules/projects/mrender/modules/mesh/gpu/cts](../../modules/projects/mrender/modules/mesh/gpu/cts) | 预览 |
| `mrender.asset` | [modules/projects/mrender/modules/asset](../../modules/projects/mrender/modules/asset) | 预览 |
| `mrender.effect` | [modules/projects/mrender/modules/effect](../../modules/projects/mrender/modules/effect) | 稳定 |
| `mrender.rhi.sdl` | [modules/projects/mrender/modules/rhi/sdl](../../modules/projects/mrender/modules/rhi/sdl) | 稳定 |
| `mrender.tool` | [modules/projects/mrender/apps/mrender](../../modules/projects/mrender/apps/mrender) | 预览 |
| `mrender.rhi.webgpu` | [modules/projects/mrender/modules/rhi/webgpu](../../modules/projects/mrender/modules/rhi/webgpu) | 稳定 |
| `mrender.rhi.webgl` | [modules/projects/mrender/modules/rhi/webgl](../../modules/projects/mrender/modules/rhi/webgl) | 稳定 |
| `mrender.devtools` | [modules/projects/mrender/tools/devtools](../../modules/projects/mrender/tools/devtools) | 稳定 |

### meng

| 包 | 目录 | 标注 |
|---|---|---|
| `meng.dynamics` | [modules/projects/meng/modules/kernel/dynamics](../../modules/projects/meng/modules/kernel/dynamics) | 预览 |
| `meng.cellular` | [modules/projects/meng/modules/kernel/cellular](../../modules/projects/meng/modules/kernel/cellular) | 预览 |
| `meng.matter` | [modules/projects/meng/modules/kernel/matter](../../modules/projects/meng/modules/kernel/matter) | 预览 |
| `meng.particles` | [modules/projects/meng/modules/kernel/particles](../../modules/projects/meng/modules/kernel/particles) | 实验 |
| `meng.field` | [modules/projects/meng/modules/kernel/field](../../modules/projects/meng/modules/kernel/field) | 实验 |
| `meng.matter.cts` | [modules/projects/meng/modules/kernel/matter/cts](../../modules/projects/meng/modules/kernel/matter/cts) | 预览 |
| `meng.matter.lab` | [modules/projects/meng/modules/kernel/matter/lab](../../modules/projects/meng/modules/kernel/matter/lab) | 预览 |
| `meng.cellular.present` | [modules/projects/meng/modules/kernel/cellular/present](../../modules/projects/meng/modules/kernel/cellular/present) | 预览 |
| `meng.cellular.rhi` | [modules/projects/meng/modules/kernel/cellular/rhi](../../modules/projects/meng/modules/kernel/cellular/rhi) | 预览 |
| `meng.cellular.rhi.cts` | [modules/projects/meng/modules/kernel/cellular/rhi/cts](../../modules/projects/meng/modules/kernel/cellular/rhi/cts) | 预览 |
| `meng.audio` | [modules/projects/meng/modules/kernel/audio](../../modules/projects/meng/modules/kernel/audio) | 预览 |
| `meng.audio.device` | [modules/projects/meng/modules/kernel/audio/device](../../modules/projects/meng/modules/kernel/audio/device) | 预览 |
| `meng.video` | [modules/projects/meng/modules/kernel/video](../../modules/projects/meng/modules/kernel/video) | 预览 |
| `meng.video.webm` | [modules/projects/meng/modules/kernel/video/webm](../../modules/projects/meng/modules/kernel/video/webm) | 预览 |
| `meng.video.tool` | [modules/projects/meng/modules/kernel/video/tool](../../modules/projects/meng/modules/kernel/video/tool) | 预览 |
| `meng.audio.timeline` | [modules/projects/meng/modules/kernel/audio/timeline](../../modules/projects/meng/modules/kernel/audio/timeline) | 预览 |
| `meng.cli` | [modules/projects/meng/apps/meng](../../modules/projects/meng/apps/meng) | 实验 |
| `meng.inspector` | [modules/projects/meng/apps/meng-inspector](../../modules/projects/meng/apps/meng-inspector) | 稳定 |
| `meng.audition` | [modules/projects/meng/modules/audition](../../modules/projects/meng/modules/audition) | 实验 |
| `meng.world` | [modules/projects/meng/modules/game/world](../../modules/projects/meng/modules/game/world) | 预览 |
| `meng.runtime` | [modules/projects/meng/modules/game/runtime](../../modules/projects/meng/modules/game/runtime) | 预览 |
| `meng.playtest` | [modules/projects/meng/modules/game/playtest](../../modules/projects/meng/modules/game/playtest) | 预览 |
| `meng.input` | [modules/projects/meng/modules/game/input](../../modules/projects/meng/modules/game/input) | 预览 |
| `meng.ui` | [modules/projects/meng/modules/game/ui](../../modules/projects/meng/modules/game/ui) | 预览 |
| `meng.nav` | [modules/projects/meng/modules/game/nav](../../modules/projects/meng/modules/game/nav) | 预览 |
| `meng.nav.cts` | [modules/projects/meng/modules/game/nav/cts](../../modules/projects/meng/modules/game/nav/cts) | 预览 |
| `meng.devtools` | [modules/projects/meng/tools/devtools](../../modules/projects/meng/tools/devtools) | 稳定 |

### gongfu

| 包 | 目录 | 标注 |
|---|---|---|
| `gongfu` | [modules/projects/gongfu](../../modules/projects/gongfu) | 实验 |
| `gongfu.data` | [modules/projects/gongfu/modules/data](../../modules/projects/gongfu/modules/data) | 实验 |
| `gongfu.present2d` | [modules/projects/gongfu/modules/present2d](../../modules/projects/gongfu/modules/present2d) | 实验 |
| `gongfu.rules` | [modules/projects/gongfu/modules/rules](../../modules/projects/gongfu/modules/rules) | 实验 |
| `gongfu.studio` | [modules/projects/gongfu/apps/gongfu-studio](../../modules/projects/gongfu/apps/gongfu-studio) | 实验 |
| `gongfu.devtools` | [modules/projects/gongfu/tools/devtools](../../modules/projects/gongfu/tools/devtools) | 实验 |

### mlibs

| 包 | 目录 | 标注 |
|---|---|---|
| `mlibs.ops` | [modules/base/ops](../../modules/base/ops) | 稳定 |
| `mlibs.build` | [modules/base/build](../../modules/base/build) | 稳定 |
| `mlibs.compose` | [modules/base/compose](../../modules/base/compose) | 预览 |
| `mlibs.cts` | [modules/base/cts](../../modules/base/cts) | 稳定 |
| `mlibs.delivery` | [modules/base/delivery](../../modules/base/delivery) | 预览 |
| `mlibs.expr` | [modules/base/expr](../../modules/base/expr) | 稳定 |
| `mlibs.dynamics` | [modules/base/dynamics](../../modules/base/dynamics) | 预览 |
| `mlibs.geom` | [modules/base/geom](../../modules/base/geom) | 稳定 |
| `mlibs.shape` | [modules/base/shape](../../modules/base/shape) | 实验 |
| `mlibs.http` | [modules/base/http](../../modules/base/http) | 预览 |
| `mlibs.crypto` | [modules/base/crypto](../../modules/base/crypto) | 预览 |
| `mlibs.signal` | [modules/base/signal](../../modules/base/signal) | 预览 |
| `mlibs.image` | [modules/base/image](../../modules/base/image) | 稳定 |
| `mlibs.input` | [modules/base/input](../../modules/base/input) | 稳定 |
| `mlibs.json` | [modules/base/json](../../modules/base/json) | 稳定 |
| `mlibs.lottie` | [modules/base/lottie](../../modules/base/lottie) | 预览 |
| `mlibs.project` | [modules/base/project](../../modules/base/project) | 预览 |
| `mlibs.ts` | [modules/base/ts](../../modules/base/ts) | 稳定 |
| `mlibs.schema` | [modules/base/schema](../../modules/base/schema) | 预览 |
| `mlibs.schema.tool` | [modules/base/schema/tool](../../modules/base/schema/tool) | 预览 |
| `mlibs.xdef` | [modules/base/xdef](../../modules/base/xdef) | 稳定 |
| `mlibs.xdef.tool` | [modules/base/xdef/tool](../../modules/base/xdef/tool) | 预览 |
| `mlibs.math` | [modules/base/math](../../modules/base/math) | 稳定 |
| `mlibs.memory` | [modules/base/memory](../../modules/base/memory) | 稳定 |
| `mlibs.pipeline` | [modules/base/pipeline](../../modules/base/pipeline) | 稳定 |
| `mcpplibs.mpal` | [modules/base/mpal](../../modules/base/mpal) | 预览 |
| `mlibs.simulation` | [modules/base/simulation](../../modules/base/simulation) | 稳定 |
| `mlibs.statechart` | [modules/base/statechart](../../modules/base/statechart) | 预览 |
| `mlibs.svg` | [modules/base/svg](../../modules/base/svg) | 预览 |
| `mlibs.unicode` | [modules/base/unicode](../../modules/base/unicode) | 稳定 |
| `mlibs.utils` | [modules/base/utils](../../modules/base/utils) | 稳定 |
| `mlibs.rhi` | [modules/gfx/rhi](../../modules/gfx/rhi) | 稳定 |
| `mlibs.rhi.cts` | [modules/gfx/rhi/cts](../../modules/gfx/rhi/cts) | 稳定 |
| `mlibs.shader` | [modules/gfx/shader](../../modules/gfx/shader) | 稳定 |
| `mlibs.shader.rules` | [modules/gfx/shader/rules](../../modules/gfx/shader/rules) | 稳定 |
| `mlibs.i18n` | [modules/content/i18n](../../modules/content/i18n) | 稳定 |
| `mlibs.i18n.cldr` | [modules/content/i18n/cldr](../../modules/content/i18n/cldr) | 稳定 |
| `mlibs.layout` | [modules/content/layout](../../modules/content/layout) | 稳定 |
| `mlibs.markdown` | [modules/content/markdown](../../modules/content/markdown) | 稳定 |
| `mlibs.text` | [modules/content/text](../../modules/content/text) | 稳定 |
| `mlibs.text.harfbuzz` | [modules/content/text/harfbuzz](../../modules/content/text/harfbuzz) | 稳定 |
| `mlibs.text.subset` | [modules/content/text/subset](../../modules/content/text/subset) | 稳定 |
| `mlibs.text.fonts` | [modules/content/text/fonts](../../modules/content/text/fonts) | 稳定 |
| `mlibs.text.fonts.han` | [modules/content/text/fonts/han](../../modules/content/text/fonts/han) | 稳定 |
| `mlibs.text.fonts.arabic` | [modules/content/text/fonts/arabic](../../modules/content/text/fonts/arabic) | 稳定 |
| `mlibs.text.fonts.emoji` | [modules/content/text/fonts/emoji](../../modules/content/text/fonts/emoji) | 稳定 |
| `mlibs.text.fonts.mono` | [modules/content/text/fonts/mono](../../modules/content/text/fonts/mono) | 稳定 |
| `mlibs.text.fonts.math` | [modules/content/text/fonts/math](../../modules/content/text/fonts/math) | 稳定 |
| `mlibs.text.fonts.stix` | [modules/content/text/fonts/stix](../../modules/content/text/fonts/stix) | 稳定 |
| `mcpplibs.mpal.devtools` | [modules/base/mpal/tools/devtools](../../modules/base/mpal/tools/devtools) | 稳定 |

### 例子

| 包 | 目录 | 标注 |
|---|---|---|
| `omui.example.hello-im` | [examples/01-hello-im](../../examples/01-hello-im) | 稳定 |
| `omui.example.hello-ts` | [examples/02-hello-ts](../../examples/02-hello-ts) | 稳定 |
| `omui.example.counter` | [examples/03-counter](../../examples/03-counter) | 稳定 |
| `omui.example.rating` | [examples/04-rating](../../examples/04-rating) | 稳定 |
| `omui.example.contrast` | [examples/05-contrast](../../examples/05-contrast) | 稳定 |
| `omui.example.theming` | [examples/06-theming](../../examples/06-theming) | 稳定 |
| `omui.example.headless-and-agent` | [examples/07-headless-and-agent](../../examples/07-headless-and-agent) | 稳定 |
| `omui.example.markdown-viewer` | [examples/08-markdown-viewer](../../examples/08-markdown-viewer) | 稳定 |
| `omui.example.markdown-stream` | [examples/09-markdown-stream](../../examples/09-markdown-stream) | 稳定 |
| `omui.example.canvas-basics` | [examples/10-canvas-basics](../../examples/10-canvas-basics) | 稳定 |
| `omui.example.notes` | [examples/12-notes](../../examples/12-notes) | 稳定 |

### magent

| 包 | 目录 | 标注 |
|---|---|---|
| `meng.agent.control` | [modules/projects/magent/modules/control](../../modules/projects/magent/modules/control) | 稳定 |
| `meng.agent` | [modules/projects/magent](../../modules/projects/magent) | 稳定 |
| `meng.agent.cts` | [modules/projects/magent/modules/cts](../../modules/projects/magent/modules/cts) | 稳定 |
| `meng.agent.devtools` | [modules/projects/magent/tools/devtools](../../modules/projects/magent/tools/devtools) | 稳定 |

### 构建插件（mcpp）

| 包 | 目录 | 标注 |
|---|---|---|
| `omui.build` | [mcpp/build](../../mcpp/build) | 稳定 |

### mstudio

| 包 | 目录 | 标注 |
|---|---|---|
| `mstudio` | [modules/projects/mstudio](../../modules/projects/mstudio) | 预览 |
| `mstudio.designer` | [modules/projects/mstudio/modules/designer](../../modules/projects/mstudio/modules/designer) | 预览 |
| `mstudio.assets` | [modules/projects/mstudio/modules/assets](../../modules/projects/mstudio/modules/assets) | 预览 |
| `mstudio.vector` | [modules/projects/mstudio/modules/vector](../../modules/projects/mstudio/modules/vector) | 预览 |
| `mstudio.part` | [modules/projects/mstudio/modules/part](../../modules/projects/mstudio/modules/part) | 实验 |
| `mstudio.editors` | [modules/projects/mstudio/modules/editors](../../modules/projects/mstudio/modules/editors) | 预览 |
| `mstudio.project` | [modules/projects/mstudio/modules/project](../../modules/projects/mstudio/modules/project) | 预览 |
| `mstudio.plugin.cts` | [modules/projects/mstudio/modules/plugin/cts](../../modules/projects/mstudio/modules/plugin/cts) | 预览 |
| `mstudio.workspace` | [modules/projects/mstudio/modules/workspace](../../modules/projects/mstudio/modules/workspace) | 实验 |
| `mstudio.cli` | [modules/projects/mstudio/apps/mstudio](../../modules/projects/mstudio/apps/mstudio) | 预览 |
| `mstudio.devhost` | [modules/projects/mstudio/apps/mstudio-devhost](../../modules/projects/mstudio/apps/mstudio-devhost) | 稳定 |
| `mstudio.player` | [modules/projects/mstudio/apps/mstudio-player](../../modules/projects/mstudio/apps/mstudio-player) | 预览 |
| `mstudio.page` | [modules/projects/mstudio/apps/mstudio-page](../../modules/projects/mstudio/apps/mstudio-page) | 实验 |
| `mstudio.example.live_design` | [modules/projects/mstudio/examples/live-design](../../modules/projects/mstudio/examples/live-design) | 稳定 |
| `mstudio.example.one_dot` | [modules/projects/mstudio/examples/one-dot](../../modules/projects/mstudio/examples/one-dot) | 预览 |
| `mstudio.example.status_bar` | [modules/projects/mstudio/examples/status-bar](../../modules/projects/mstudio/examples/status-bar) | 预览 |
| `mstudio.example.tables` | [modules/projects/mstudio/examples/tables](../../modules/projects/mstudio/examples/tables) | 预览 |
| `mstudio.devtools` | [modules/projects/mstudio/tools/devtools](../../modules/projects/mstudio/tools/devtools) | 预览 |

### oweb

| 包 | 目录 | 标注 |
|---|---|---|
| `oweb` | [modules/projects/oweb](../../modules/projects/oweb) | 预览 |
| `oweb.shell` | [modules/projects/oweb/modules/shell](../../modules/projects/oweb/modules/shell) | 预览 |
| `oweb.reader` | [modules/projects/oweb/modules/reader](../../modules/projects/oweb/modules/reader) | 预览 |
| `oweb.rules` | [modules/projects/oweb/modules/rules](../../modules/projects/oweb/modules/rules) | 预览 |
| `oweb.devtools` | [modules/projects/oweb/tools/devtools](../../modules/projects/oweb/tools/devtools) | 预览 |

### 作品（showcase）

| 包 | 目录 | 标注 |
|---|---|---|
| `showcase.devtools` | [showcase/tools/devtools](../../showcase/tools/devtools) | 预览 |
| `showcase.fighting` | [showcase/fighting](../../showcase/fighting) | 实验 |
| `showcase.fighting.headless` | [showcase/fighting/headless](../../showcase/fighting/headless) | 实验 |
| `showcase.promo_video` | [showcase/promo-video](../../showcase/promo-video) | 预览 |
| `showcase.widget_breakout` | [showcase/widget-breakout](../../showcase/widget-breakout) | 预览 |
| `showcase.widget_breakout.headless` | [showcase/widget-breakout/headless](../../showcase/widget-breakout/headless) | 预览 |
| `showcase.kiln` | [showcase/kiln](../../showcase/kiln) | 预览 |
| `showcase.kiln.window` | [showcase/kiln/window](../../showcase/kiln/window) | 预览 |
| `showcase.quay` | [showcase/quay](../../showcase/quay) | 预览 |
| `showcase.quay.play` | [showcase/quay/play](../../showcase/quay/play) | 预览 |
| `showcase.quay.window` | [showcase/quay/window](../../showcase/quay/window) | 预览 |
| `showcase.glade.headless` | [showcase/glade/headless](../../showcase/glade/headless) | 实验 |
| `showcase.swarm.headless` | [showcase/swarm/headless](../../showcase/swarm/headless) | 实验 |
| `showcase.swarm.window` | [showcase/swarm/window](../../showcase/swarm/window) | 实验 |

### 官网

| 包 | 目录 | 标注 |
|---|---|---|
| `site.devtools` | [site/tools/devtools](../../site/tools/devtools) | 预览 |
| `site` | [site](../../site) | 预览 |

### 仓库测试

| 包 | 目录 | 标注 |
|---|---|---|
| `showcase.bench` | [tests/bench](../../tests/bench) | 稳定 |
| `showcase.bench.competitors` | [tests/bench/competitors](../../tests/bench/competitors) | 稳定 |
| `showcase.bench.competitors.apps` | [tests/bench/competitors/apps](../../tests/bench/competitors/apps) | 稳定 |
| `showcase.bench.formula` | [tests/bench/competitors/formula](../../tests/bench/competitors/formula) | 稳定 |
| `omui.size.terminal` | [tests/size/terminal](../../tests/size/terminal) | 预览 |
| `omui.size.terminal-agent` | [tests/size/terminal-agent](../../tests/size/terminal-agent) | 预览 |
| `omui.size.yard` | [tests/size/yard](../../tests/size/yard) | 稳定 |
| `mlibs.features` | [tests/features](../../tests/features) | 稳定 |
| `acme.plugins` | [tests/plugins](../../tests/plugins) | 稳定 |

### 仓库工具

| 包 | 目录 | 标注 |
|---|---|---|
| `mlibs.devtools` | [tools/devtools](../../tools/devtools) | 稳定 |

由仓库工具（mlibs.devtools）的 `docs` 命令从每个包的 manifest 生成，不要手改。
