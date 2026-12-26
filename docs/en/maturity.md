# Maturity

Every package of omui 0.1 carries one of three labels in its manifest (`[package.metadata.openmui] maturity`; release plan §2.1, D-189). The label is a promise about the package's default public surface; quality and the stability of its interface are two separate things it speaks for.

| Label | Quality | Stability | Public claims | May be depended on by |
|---|---|---|---|---|
| **Stable** | every quality gate of the release (plan §8) | source-compatible within 0.1.x; specification-level names follow the specification's version | in the claims ledger | everything |
| **Preview** | every quality gate, within its stated scope — narrow and complete | the interface will change; each change is listed in the release notes | in the claims ledger, with its scope | preview, experimental packages and works |
| **Experimental** | the basic gate: it builds on every tier-1 platform, one headless check shows it holds, its README says its target and gap | none | none; it is on the [Experimental](experimental.md) page with its target and gap | experimental packages and works only |

A capability below its package's label is marked in its project's feature table and kept behind a feature. The lint (`maturity`) holds every library to depend by default only on packages at its label or above.

## By project

| Project | stable | preview | experimental |
|---|---|---|---|
| omui | 29 | 9 | 1 |
| hanim | 3 | 6 | 2 |
| mrender | 10 | 12 | 0 |
| meng | 2 | 21 | 4 |
| gongfu | 0 | 0 | 6 |
| mlibs | 35 | 14 | 1 |
| examples | 11 | 0 | 0 |
| magent | 4 | 0 | 0 |
| build plugins (mcpp) | 1 | 0 | 0 |
| mstudio | 2 | 13 | 3 |
| oweb | 0 | 5 | 0 |
| works (showcase) | 0 | 9 | 5 |
| site | 0 | 2 | 0 |
| repository tests | 7 | 2 | 0 |
| repository tools | 1 | 0 | 0 |

### omui

| Package | Directory | Label |
|---|---|---|
| `omui.abi` | [modules/projects/omui/modules/abi](../../modules/projects/omui/modules/abi) | stable |
| `omui.accessibility` | [modules/projects/omui/modules/accessibility](../../modules/projects/omui/modules/accessibility) | stable |
| `omui.accessibility.bridge` | [modules/projects/omui/modules/accessibility/bridge](../../modules/projects/omui/modules/accessibility/bridge) | stable |
| `omui.agent` | [modules/projects/omui/modules/agent](../../modules/projects/omui/modules/agent) | stable |
| `omui.core` | [modules/projects/omui](../../modules/projects/omui) | stable |
| `omui.sdk` | [modules/projects/omui/modules/sdk](../../modules/projects/omui/modules/sdk) | stable |
| `omui.expr` | [modules/projects/omui/modules/expr](../../modules/projects/omui/modules/expr) | stable |
| `omui.host.headless` | [modules/projects/omui/modules/host/headless](../../modules/projects/omui/modules/host/headless) | stable |
| `omui.host.terminal` | [modules/projects/omui/modules/host/terminal](../../modules/projects/omui/modules/host/terminal) | preview |
| `omui.host.android` | [modules/projects/omui/modules/host/android](../../modules/projects/omui/modules/host/android) | preview |
| `omui.host.sdl3` | [modules/projects/omui/modules/host/sdl3](../../modules/projects/omui/modules/host/sdl3) | stable |
| `omui.host.sdl3.gpu` | [modules/projects/omui/modules/host/sdl3/gpu](../../modules/projects/omui/modules/host/sdl3/gpu) | stable |
| `omui.host.web` | [modules/projects/omui/modules/host/web](../../modules/projects/omui/modules/host/web) | stable |
| `omui.native` | [modules/projects/omui/modules/native](../../modules/projects/omui/modules/native) | stable |
| `omui.player` | [modules/projects/omui/modules/player](../../modules/projects/omui/modules/player) | stable |
| `omui.player.cts` | [modules/projects/omui/modules/player/cts](../../modules/projects/omui/modules/player/cts) | stable |
| `omui.reflect` | [modules/projects/omui/modules/reflect](../../modules/projects/omui/modules/reflect) | experimental |
| `omui.theme` | [modules/projects/omui/modules/theme](../../modules/projects/omui/modules/theme) | stable |
| `omui.viewdoc` | [modules/projects/omui/modules/viewdoc](../../modules/projects/omui/modules/viewdoc) | stable |
| `omui.ui.base` | [modules/projects/omui/modules/components/base](../../modules/projects/omui/modules/components/base) | stable |
| `omui.ui.canvas` | [modules/projects/omui/modules/components/canvas](../../modules/projects/omui/modules/components/canvas) | stable |
| `omui.ui.curve` | [modules/projects/omui/modules/components/curve](../../modules/projects/omui/modules/components/curve) | preview |
| `omui.ui.graph` | [modules/projects/omui/modules/components/graph](../../modules/projects/omui/modules/components/graph) | preview |
| `omui.ui.viewport` | [modules/projects/omui/modules/components/viewport](../../modules/projects/omui/modules/components/viewport) | preview |
| `omui.ui.manipulate` | [modules/projects/omui/modules/components/manipulate](../../modules/projects/omui/modules/components/manipulate) | preview |
| `omui.ui.markdown` | [modules/projects/omui/modules/components/markdown](../../modules/projects/omui/modules/components/markdown) | stable |
| `omui.ui.timeline` | [modules/projects/omui/modules/components/timeline](../../modules/projects/omui/modules/components/timeline) | stable |
| `omui.lang` | [modules/projects/omui/modules/lang](../../modules/projects/omui/modules/lang) | stable |
| `omui.lang.js` | [modules/projects/omui/modules/lang/js](../../modules/projects/omui/modules/lang/js) | stable |
| `omui.lang.ts` | [modules/projects/omui/modules/lang/ts](../../modules/projects/omui/modules/lang/ts) | stable |
| `omui.cli` | [modules/projects/omui/apps/omui](../../modules/projects/omui/apps/omui) | stable |
| `omui.devtools` | [modules/projects/omui/tools/devtools](../../modules/projects/omui/tools/devtools) | stable |
| `omui.gen` | [modules/projects/omui/apps/omui-gen](../../modules/projects/omui/apps/omui-gen) | stable |
| `omui.mcp` | [modules/projects/omui/apps/omui-mcp](../../modules/projects/omui/apps/omui-mcp) | stable |
| `omui.entry.player` | [modules/projects/omui/apps/omui-player](../../modules/projects/omui/apps/omui-player) | stable |
| `omui.entry.launcher` | [modules/projects/omui/apps/omui-launch](../../modules/projects/omui/apps/omui-launch) | preview |
| `omui.cts` | [modules/projects/omui/modules/cts](../../modules/projects/omui/modules/cts) | stable |
| `omui.gallery.markdown_wall` | [modules/projects/omui/apps/markdown-wall](../../modules/projects/omui/apps/markdown-wall) | preview |
| `omui.gallery.style_gallery` | [modules/projects/omui/apps/style-gallery](../../modules/projects/omui/apps/style-gallery) | preview |

### hanim

| Package | Directory | Label |
|---|---|---|
| `sunrisepeak.hanim` | [modules/projects/hanim](../../modules/projects/hanim) | stable |
| `sunrisepeak.hanim.visual` | [modules/projects/hanim/modules/visual](../../modules/projects/hanim/modules/visual) | stable |
| `sunrisepeak.hanim.document` | [modules/projects/hanim/modules/document](../../modules/projects/hanim/modules/document) | preview |
| `sunrisepeak.hanim.scene` | [modules/projects/hanim/modules/scene](../../modules/projects/hanim/modules/scene) | experimental |
| `sunrisepeak.hanim.math` | [modules/projects/hanim/modules/math](../../modules/projects/hanim/modules/math) | experimental |
| `sunrisepeak.hanim.rhi` | [modules/projects/hanim/modules/rhi](../../modules/projects/hanim/modules/rhi) | preview |
| `sunrisepeak.hanim.studio` | [modules/projects/hanim/apps/hanim](../../modules/projects/hanim/apps/hanim) | preview |
| `sunrisepeak.hanim.player` | [modules/projects/hanim/apps/player](../../modules/projects/hanim/apps/player) | preview |
| `sunrisepeak.hanim.skeleton` | [modules/projects/hanim/modules/skeleton](../../modules/projects/hanim/modules/skeleton) | preview |
| `sunrisepeak.hanim.skeleton.cts` | [modules/projects/hanim/modules/skeleton/cts](../../modules/projects/hanim/modules/skeleton/cts) | preview |
| `sunrisepeak.hanim.devtools` | [modules/projects/hanim/tools/devtools](../../modules/projects/hanim/tools/devtools) | stable |

### mrender

| Package | Directory | Label |
|---|---|---|
| `mrender` | [modules/projects/mrender](../../modules/projects/mrender) | stable |
| `mrender.text` | [modules/projects/mrender/modules/text](../../modules/projects/mrender/modules/text) | stable |
| `mrender.graph` | [modules/projects/mrender/modules/graph](../../modules/projects/mrender/modules/graph) | stable |
| `mrender.cts` | [modules/projects/mrender/modules/cts](../../modules/projects/mrender/modules/cts) | stable |
| `mrender.cells` | [modules/projects/mrender/modules/cells](../../modules/projects/mrender/modules/cells) | preview |
| `mrender.film` | [modules/projects/mrender/modules/film](../../modules/projects/mrender/modules/film) | preview |
| `mrender.frame` | [modules/projects/mrender/modules/frame](../../modules/projects/mrender/modules/frame) | stable |
| `mrender.scene` | [modules/projects/mrender/modules/scene](../../modules/projects/mrender/modules/scene) | preview |
| `mrender.mesh` | [modules/projects/mrender/modules/mesh](../../modules/projects/mrender/modules/mesh) | preview |
| `mrender.overlay` | [modules/projects/mrender/modules/overlay](../../modules/projects/mrender/modules/overlay) | preview |
| `mrender.overlay.gpu` | [modules/projects/mrender/modules/overlay/gpu](../../modules/projects/mrender/modules/overlay/gpu) | preview |
| `mrender.particle` | [modules/projects/mrender/modules/particle](../../modules/projects/mrender/modules/particle) | preview |
| `mrender.particle.gpu` | [modules/projects/mrender/modules/particle/gpu](../../modules/projects/mrender/modules/particle/gpu) | preview |
| `mrender.mesh.gpu` | [modules/projects/mrender/modules/mesh/gpu](../../modules/projects/mrender/modules/mesh/gpu) | preview |
| `mrender.mesh.gpu.cts` | [modules/projects/mrender/modules/mesh/gpu/cts](../../modules/projects/mrender/modules/mesh/gpu/cts) | preview |
| `mrender.asset` | [modules/projects/mrender/modules/asset](../../modules/projects/mrender/modules/asset) | preview |
| `mrender.effect` | [modules/projects/mrender/modules/effect](../../modules/projects/mrender/modules/effect) | stable |
| `mrender.rhi.sdl` | [modules/projects/mrender/modules/rhi/sdl](../../modules/projects/mrender/modules/rhi/sdl) | stable |
| `mrender.tool` | [modules/projects/mrender/apps/mrender](../../modules/projects/mrender/apps/mrender) | preview |
| `mrender.rhi.webgpu` | [modules/projects/mrender/modules/rhi/webgpu](../../modules/projects/mrender/modules/rhi/webgpu) | stable |
| `mrender.rhi.webgl` | [modules/projects/mrender/modules/rhi/webgl](../../modules/projects/mrender/modules/rhi/webgl) | stable |
| `mrender.devtools` | [modules/projects/mrender/tools/devtools](../../modules/projects/mrender/tools/devtools) | stable |

### meng

| Package | Directory | Label |
|---|---|---|
| `meng.dynamics` | [modules/projects/meng/modules/kernel/dynamics](../../modules/projects/meng/modules/kernel/dynamics) | preview |
| `meng.cellular` | [modules/projects/meng/modules/kernel/cellular](../../modules/projects/meng/modules/kernel/cellular) | preview |
| `meng.matter` | [modules/projects/meng/modules/kernel/matter](../../modules/projects/meng/modules/kernel/matter) | preview |
| `meng.particles` | [modules/projects/meng/modules/kernel/particles](../../modules/projects/meng/modules/kernel/particles) | experimental |
| `meng.field` | [modules/projects/meng/modules/kernel/field](../../modules/projects/meng/modules/kernel/field) | experimental |
| `meng.matter.cts` | [modules/projects/meng/modules/kernel/matter/cts](../../modules/projects/meng/modules/kernel/matter/cts) | preview |
| `meng.matter.lab` | [modules/projects/meng/modules/kernel/matter/lab](../../modules/projects/meng/modules/kernel/matter/lab) | preview |
| `meng.cellular.present` | [modules/projects/meng/modules/kernel/cellular/present](../../modules/projects/meng/modules/kernel/cellular/present) | preview |
| `meng.cellular.rhi` | [modules/projects/meng/modules/kernel/cellular/rhi](../../modules/projects/meng/modules/kernel/cellular/rhi) | preview |
| `meng.cellular.rhi.cts` | [modules/projects/meng/modules/kernel/cellular/rhi/cts](../../modules/projects/meng/modules/kernel/cellular/rhi/cts) | preview |
| `meng.audio` | [modules/projects/meng/modules/kernel/audio](../../modules/projects/meng/modules/kernel/audio) | preview |
| `meng.audio.device` | [modules/projects/meng/modules/kernel/audio/device](../../modules/projects/meng/modules/kernel/audio/device) | preview |
| `meng.video` | [modules/projects/meng/modules/kernel/video](../../modules/projects/meng/modules/kernel/video) | preview |
| `meng.video.webm` | [modules/projects/meng/modules/kernel/video/webm](../../modules/projects/meng/modules/kernel/video/webm) | preview |
| `meng.video.tool` | [modules/projects/meng/modules/kernel/video/tool](../../modules/projects/meng/modules/kernel/video/tool) | preview |
| `meng.audio.timeline` | [modules/projects/meng/modules/kernel/audio/timeline](../../modules/projects/meng/modules/kernel/audio/timeline) | preview |
| `meng.cli` | [modules/projects/meng/apps/meng](../../modules/projects/meng/apps/meng) | experimental |
| `meng.inspector` | [modules/projects/meng/apps/meng-inspector](../../modules/projects/meng/apps/meng-inspector) | stable |
| `meng.audition` | [modules/projects/meng/modules/audition](../../modules/projects/meng/modules/audition) | experimental |
| `meng.world` | [modules/projects/meng/modules/game/world](../../modules/projects/meng/modules/game/world) | preview |
| `meng.runtime` | [modules/projects/meng/modules/game/runtime](../../modules/projects/meng/modules/game/runtime) | preview |
| `meng.playtest` | [modules/projects/meng/modules/game/playtest](../../modules/projects/meng/modules/game/playtest) | preview |
| `meng.input` | [modules/projects/meng/modules/game/input](../../modules/projects/meng/modules/game/input) | preview |
| `meng.ui` | [modules/projects/meng/modules/game/ui](../../modules/projects/meng/modules/game/ui) | preview |
| `meng.nav` | [modules/projects/meng/modules/game/nav](../../modules/projects/meng/modules/game/nav) | preview |
| `meng.nav.cts` | [modules/projects/meng/modules/game/nav/cts](../../modules/projects/meng/modules/game/nav/cts) | preview |
| `meng.devtools` | [modules/projects/meng/tools/devtools](../../modules/projects/meng/tools/devtools) | stable |

### gongfu

| Package | Directory | Label |
|---|---|---|
| `gongfu` | [modules/projects/gongfu](../../modules/projects/gongfu) | experimental |
| `gongfu.data` | [modules/projects/gongfu/modules/data](../../modules/projects/gongfu/modules/data) | experimental |
| `gongfu.present2d` | [modules/projects/gongfu/modules/present2d](../../modules/projects/gongfu/modules/present2d) | experimental |
| `gongfu.rules` | [modules/projects/gongfu/modules/rules](../../modules/projects/gongfu/modules/rules) | experimental |
| `gongfu.studio` | [modules/projects/gongfu/apps/gongfu-studio](../../modules/projects/gongfu/apps/gongfu-studio) | experimental |
| `gongfu.devtools` | [modules/projects/gongfu/tools/devtools](../../modules/projects/gongfu/tools/devtools) | experimental |

### mlibs

| Package | Directory | Label |
|---|---|---|
| `mlibs.ops` | [modules/base/ops](../../modules/base/ops) | stable |
| `mlibs.build` | [modules/base/build](../../modules/base/build) | stable |
| `mlibs.compose` | [modules/base/compose](../../modules/base/compose) | preview |
| `mlibs.cts` | [modules/base/cts](../../modules/base/cts) | stable |
| `mlibs.delivery` | [modules/base/delivery](../../modules/base/delivery) | preview |
| `mlibs.expr` | [modules/base/expr](../../modules/base/expr) | stable |
| `mlibs.dynamics` | [modules/base/dynamics](../../modules/base/dynamics) | preview |
| `mlibs.geom` | [modules/base/geom](../../modules/base/geom) | stable |
| `mlibs.shape` | [modules/base/shape](../../modules/base/shape) | experimental |
| `mlibs.http` | [modules/base/http](../../modules/base/http) | preview |
| `mlibs.crypto` | [modules/base/crypto](../../modules/base/crypto) | preview |
| `mlibs.signal` | [modules/base/signal](../../modules/base/signal) | preview |
| `mlibs.image` | [modules/base/image](../../modules/base/image) | stable |
| `mlibs.input` | [modules/base/input](../../modules/base/input) | stable |
| `mlibs.json` | [modules/base/json](../../modules/base/json) | stable |
| `mlibs.lottie` | [modules/base/lottie](../../modules/base/lottie) | preview |
| `mlibs.project` | [modules/base/project](../../modules/base/project) | preview |
| `mlibs.ts` | [modules/base/ts](../../modules/base/ts) | stable |
| `mlibs.schema` | [modules/base/schema](../../modules/base/schema) | preview |
| `mlibs.schema.tool` | [modules/base/schema/tool](../../modules/base/schema/tool) | preview |
| `mlibs.xdef` | [modules/base/xdef](../../modules/base/xdef) | stable |
| `mlibs.xdef.tool` | [modules/base/xdef/tool](../../modules/base/xdef/tool) | preview |
| `mlibs.math` | [modules/base/math](../../modules/base/math) | stable |
| `mlibs.memory` | [modules/base/memory](../../modules/base/memory) | stable |
| `mlibs.pipeline` | [modules/base/pipeline](../../modules/base/pipeline) | stable |
| `mcpplibs.mpal` | [modules/base/mpal](../../modules/base/mpal) | preview |
| `mlibs.simulation` | [modules/base/simulation](../../modules/base/simulation) | stable |
| `mlibs.statechart` | [modules/base/statechart](../../modules/base/statechart) | preview |
| `mlibs.svg` | [modules/base/svg](../../modules/base/svg) | preview |
| `mlibs.unicode` | [modules/base/unicode](../../modules/base/unicode) | stable |
| `mlibs.utils` | [modules/base/utils](../../modules/base/utils) | stable |
| `mlibs.rhi` | [modules/gfx/rhi](../../modules/gfx/rhi) | stable |
| `mlibs.rhi.cts` | [modules/gfx/rhi/cts](../../modules/gfx/rhi/cts) | stable |
| `mlibs.shader` | [modules/gfx/shader](../../modules/gfx/shader) | stable |
| `mlibs.shader.rules` | [modules/gfx/shader/rules](../../modules/gfx/shader/rules) | stable |
| `mlibs.i18n` | [modules/content/i18n](../../modules/content/i18n) | stable |
| `mlibs.i18n.cldr` | [modules/content/i18n/cldr](../../modules/content/i18n/cldr) | stable |
| `mlibs.layout` | [modules/content/layout](../../modules/content/layout) | stable |
| `mlibs.markdown` | [modules/content/markdown](../../modules/content/markdown) | stable |
| `mlibs.text` | [modules/content/text](../../modules/content/text) | stable |
| `mlibs.text.harfbuzz` | [modules/content/text/harfbuzz](../../modules/content/text/harfbuzz) | stable |
| `mlibs.text.subset` | [modules/content/text/subset](../../modules/content/text/subset) | stable |
| `mlibs.text.fonts` | [modules/content/text/fonts](../../modules/content/text/fonts) | stable |
| `mlibs.text.fonts.han` | [modules/content/text/fonts/han](../../modules/content/text/fonts/han) | stable |
| `mlibs.text.fonts.arabic` | [modules/content/text/fonts/arabic](../../modules/content/text/fonts/arabic) | stable |
| `mlibs.text.fonts.emoji` | [modules/content/text/fonts/emoji](../../modules/content/text/fonts/emoji) | stable |
| `mlibs.text.fonts.mono` | [modules/content/text/fonts/mono](../../modules/content/text/fonts/mono) | stable |
| `mlibs.text.fonts.math` | [modules/content/text/fonts/math](../../modules/content/text/fonts/math) | stable |
| `mlibs.text.fonts.stix` | [modules/content/text/fonts/stix](../../modules/content/text/fonts/stix) | stable |
| `mcpplibs.mpal.devtools` | [modules/base/mpal/tools/devtools](../../modules/base/mpal/tools/devtools) | stable |

### examples

| Package | Directory | Label |
|---|---|---|
| `omui.example.hello-im` | [examples/01-hello-im](../../examples/01-hello-im) | stable |
| `omui.example.hello-ts` | [examples/02-hello-ts](../../examples/02-hello-ts) | stable |
| `omui.example.counter` | [examples/03-counter](../../examples/03-counter) | stable |
| `omui.example.rating` | [examples/04-rating](../../examples/04-rating) | stable |
| `omui.example.contrast` | [examples/05-contrast](../../examples/05-contrast) | stable |
| `omui.example.theming` | [examples/06-theming](../../examples/06-theming) | stable |
| `omui.example.headless-and-agent` | [examples/07-headless-and-agent](../../examples/07-headless-and-agent) | stable |
| `omui.example.markdown-viewer` | [examples/08-markdown-viewer](../../examples/08-markdown-viewer) | stable |
| `omui.example.markdown-stream` | [examples/09-markdown-stream](../../examples/09-markdown-stream) | stable |
| `omui.example.canvas-basics` | [examples/10-canvas-basics](../../examples/10-canvas-basics) | stable |
| `omui.example.notes` | [examples/12-notes](../../examples/12-notes) | stable |

### magent

| Package | Directory | Label |
|---|---|---|
| `meng.agent.control` | [modules/projects/magent/modules/control](../../modules/projects/magent/modules/control) | stable |
| `meng.agent` | [modules/projects/magent](../../modules/projects/magent) | stable |
| `meng.agent.cts` | [modules/projects/magent/modules/cts](../../modules/projects/magent/modules/cts) | stable |
| `meng.agent.devtools` | [modules/projects/magent/tools/devtools](../../modules/projects/magent/tools/devtools) | stable |

### build plugins (mcpp)

| Package | Directory | Label |
|---|---|---|
| `omui.build` | [mcpp/build](../../mcpp/build) | stable |

### mstudio

| Package | Directory | Label |
|---|---|---|
| `mstudio` | [modules/projects/mstudio](../../modules/projects/mstudio) | preview |
| `mstudio.designer` | [modules/projects/mstudio/modules/designer](../../modules/projects/mstudio/modules/designer) | preview |
| `mstudio.assets` | [modules/projects/mstudio/modules/assets](../../modules/projects/mstudio/modules/assets) | preview |
| `mstudio.vector` | [modules/projects/mstudio/modules/vector](../../modules/projects/mstudio/modules/vector) | preview |
| `mstudio.part` | [modules/projects/mstudio/modules/part](../../modules/projects/mstudio/modules/part) | experimental |
| `mstudio.editors` | [modules/projects/mstudio/modules/editors](../../modules/projects/mstudio/modules/editors) | preview |
| `mstudio.project` | [modules/projects/mstudio/modules/project](../../modules/projects/mstudio/modules/project) | preview |
| `mstudio.plugin.cts` | [modules/projects/mstudio/modules/plugin/cts](../../modules/projects/mstudio/modules/plugin/cts) | preview |
| `mstudio.workspace` | [modules/projects/mstudio/modules/workspace](../../modules/projects/mstudio/modules/workspace) | experimental |
| `mstudio.cli` | [modules/projects/mstudio/apps/mstudio](../../modules/projects/mstudio/apps/mstudio) | preview |
| `mstudio.devhost` | [modules/projects/mstudio/apps/mstudio-devhost](../../modules/projects/mstudio/apps/mstudio-devhost) | stable |
| `mstudio.player` | [modules/projects/mstudio/apps/mstudio-player](../../modules/projects/mstudio/apps/mstudio-player) | preview |
| `mstudio.page` | [modules/projects/mstudio/apps/mstudio-page](../../modules/projects/mstudio/apps/mstudio-page) | experimental |
| `mstudio.example.live_design` | [modules/projects/mstudio/examples/live-design](../../modules/projects/mstudio/examples/live-design) | stable |
| `mstudio.example.one_dot` | [modules/projects/mstudio/examples/one-dot](../../modules/projects/mstudio/examples/one-dot) | preview |
| `mstudio.example.status_bar` | [modules/projects/mstudio/examples/status-bar](../../modules/projects/mstudio/examples/status-bar) | preview |
| `mstudio.example.tables` | [modules/projects/mstudio/examples/tables](../../modules/projects/mstudio/examples/tables) | preview |
| `mstudio.devtools` | [modules/projects/mstudio/tools/devtools](../../modules/projects/mstudio/tools/devtools) | preview |

### oweb

| Package | Directory | Label |
|---|---|---|
| `oweb` | [modules/projects/oweb](../../modules/projects/oweb) | preview |
| `oweb.shell` | [modules/projects/oweb/modules/shell](../../modules/projects/oweb/modules/shell) | preview |
| `oweb.reader` | [modules/projects/oweb/modules/reader](../../modules/projects/oweb/modules/reader) | preview |
| `oweb.rules` | [modules/projects/oweb/modules/rules](../../modules/projects/oweb/modules/rules) | preview |
| `oweb.devtools` | [modules/projects/oweb/tools/devtools](../../modules/projects/oweb/tools/devtools) | preview |

### works (showcase)

| Package | Directory | Label |
|---|---|---|
| `showcase.devtools` | [showcase/tools/devtools](../../showcase/tools/devtools) | preview |
| `showcase.fighting` | [showcase/fighting](../../showcase/fighting) | experimental |
| `showcase.fighting.headless` | [showcase/fighting/headless](../../showcase/fighting/headless) | experimental |
| `showcase.promo_video` | [showcase/promo-video](../../showcase/promo-video) | preview |
| `showcase.widget_breakout` | [showcase/widget-breakout](../../showcase/widget-breakout) | preview |
| `showcase.widget_breakout.headless` | [showcase/widget-breakout/headless](../../showcase/widget-breakout/headless) | preview |
| `showcase.kiln` | [showcase/kiln](../../showcase/kiln) | preview |
| `showcase.kiln.window` | [showcase/kiln/window](../../showcase/kiln/window) | preview |
| `showcase.quay` | [showcase/quay](../../showcase/quay) | preview |
| `showcase.quay.play` | [showcase/quay/play](../../showcase/quay/play) | preview |
| `showcase.quay.window` | [showcase/quay/window](../../showcase/quay/window) | preview |
| `showcase.glade.headless` | [showcase/glade/headless](../../showcase/glade/headless) | experimental |
| `showcase.swarm.headless` | [showcase/swarm/headless](../../showcase/swarm/headless) | experimental |
| `showcase.swarm.window` | [showcase/swarm/window](../../showcase/swarm/window) | experimental |

### site

| Package | Directory | Label |
|---|---|---|
| `site.devtools` | [site/tools/devtools](../../site/tools/devtools) | preview |
| `site` | [site](../../site) | preview |

### repository tests

| Package | Directory | Label |
|---|---|---|
| `showcase.bench` | [tests/bench](../../tests/bench) | stable |
| `showcase.bench.competitors` | [tests/bench/competitors](../../tests/bench/competitors) | stable |
| `showcase.bench.competitors.apps` | [tests/bench/competitors/apps](../../tests/bench/competitors/apps) | stable |
| `showcase.bench.formula` | [tests/bench/competitors/formula](../../tests/bench/competitors/formula) | stable |
| `omui.size.terminal` | [tests/size/terminal](../../tests/size/terminal) | preview |
| `omui.size.terminal-agent` | [tests/size/terminal-agent](../../tests/size/terminal-agent) | preview |
| `omui.size.yard` | [tests/size/yard](../../tests/size/yard) | stable |
| `mlibs.features` | [tests/features](../../tests/features) | stable |
| `acme.plugins` | [tests/plugins](../../tests/plugins) | stable |

### repository tools

| Package | Directory | Label |
|---|---|---|
| `mlibs.devtools` | [tools/devtools](../../tools/devtools) | stable |

Generated by the `docs` command of the repositories' tool (mlibs.devtools) from every package's manifest; do not edit.
