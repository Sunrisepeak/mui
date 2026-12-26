# meng's packages

One row a package, with its label (`maturity`). Each package's README is beside its sources; the layers are in [design](design.md). Two halves with omui between them: the kernels below the interface may be used by hanim and omui and never use the game layer or omui; the game layer above it runs headless, and only the bridge `meng.ui` knows omui.

## The kernels

| Package | Label | What it is |
|---|---|---|
| [meng.matter](../modules/kernel/matter) | preview | Materials as rows of properties, their states as channels, laws that read properties only |
| [meng.matter.cts](../modules/kernel/matter/cts) | preview | Conformance of a carrier of matter: the reference step's bits, step after step |
| [meng.matter.lab](../modules/kernel/matter/lab) | preview | The material lab: matter designed live by people and agents, headless |
| [meng.cellular](../modules/kernel/cellular) | preview | Prepared integer field rules with immutable reads, bounded neighbourhoods and tiled writes |
| [meng.cellular.present](../modules/kernel/cellular/present) | preview | A cellular field as one image |
| [meng.cellular.rhi](../modules/kernel/cellular/rhi), [.cts](../modules/kernel/cellular/rhi/cts) | preview | The rule as a compute kernel on an `mlibs.rhi` device, held to the CPU bit for bit |
| [meng.dynamics](../modules/kernel/dynamics) | preview | Solved simulation: rigid families in 2D and 3D, bodies as agents' subjects, materials from meng.matter |
| [meng.field](../modules/kernel/field) | experimental | The air as a carrier of matter, and the wind warm air makes |
| [meng.particles](../modules/kernel/particles) | experimental | Particles in 3D as a carrier of matter, under the same laws |
| [meng.audio](../modules/kernel/audio) | preview | Sounds and music as data, mixed in blocks with nothing allocated, the same bits everywhere |
| [meng.audio.device](../modules/kernel/audio/device) | preview | A mixer heard: the system's output through miniaudio, or a null backend |
| [meng.audio.timeline](../modules/kernel/audio/timeline) | preview | A timeline's automation on the sample clock |
| [meng.video](../modules/kernel/video) | preview | Frames and a sound track encoded on exact counts; codecs as plugins |
| [meng.video.webm](../modules/kernel/video/webm) | preview | WebM (VP9 and Opus): an encoder plugin and a decoder |
| [meng.video.tool](../modules/kernel/video/tool) | preview | The command `video`: films rendered, stills, descriptions checked, files probed |

## The game layer

| Package | Label | What it is |
|---|---|---|
| [meng.world](../modules/game/world) | preview | Entities and components in fixed columns of plain data: deterministic order, a snapshot is one copy |
| [meng.runtime](../modules/game/runtime) | preview | A game on its own: its steps, an agent player's lane, the game as a subject; rollback (`net`, experimental) |
| [meng.playtest](../modules/game/playtest) | preview | A game played by branching ahead: ways forward, and where and why it is stuck |
| [meng.input](../modules/game/input) | preview | Keys, gamepads and the pointer bound to a game's actions, sampled once a frame |
| [meng.nav](../modules/game/nav), [.cts](../modules/game/nav/cts) | preview | Navigation: tiled navmeshes, paths, crowds, obstacles and links, one deterministic world |
| [meng.ui](../modules/game/ui) | preview | The bridge: a game inside omui, paced on its clock, given its keys and pointer |

## The tools

| Package | Label | What it is |
|---|---|---|
| [meng.cli](../apps/meng) | experimental | The total entry `meng`: one command and one MCP server over every project's toolkit |
| [meng.inspector](../apps/meng-inspector) | stable | The Inspector: a running application's tree, nodes, frame times, pipeline and time |
| [meng.audition](../modules/audition) | experimental | A timeline's gain automation heard on a real bus and seen in a headless view |
| [meng.devtools](../tools/devtools) | stable | `meng-devtools`: the repositories' common commands for this repository |
