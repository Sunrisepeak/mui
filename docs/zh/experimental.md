# 实验

0.1 里标为实验、随发布提供的部分（D-199）：一级平台都能构建，一条无头验证说明它成立，但离它自己的目标还有差距，目标不降。稳定与预览的包不依赖它。每一条是该模块 README 的 Experimental 一节（英文原文）：目标、现状、差距、局限，以及到预览的毕业条件。

## omui.reflect

包：`omui.reflect` · [README](../../modules/projects/omui/modules/reflect/README.md)

- **目标**：forms and inspectors from C++ types with no contract written, once C++26 reflection is in the toolchains every tier-1 row builds with.
- **现状**：`form(signal)` and its controls, `to_value` and `from_value`, `fields<T>()`, verified in standalone graphs only. Inside openmui's graph GCC 16.1 does not build it (V-08, above); `omui-devtools check reflect` builds the smallest graph with the conflict, warns while it fails, and runs the suite once it builds.
- **差距**：the basic gate itself, for a reason outside the project: no tier-1 toolchain builds C++26 reflection beside C headers (GCC 16.1: V-08; Clang 23 has no `-freflection`), so it builds on no row and its one headless check, the suite, waits; nothing else depends on it.
- **局限**：a form edits strings, bools, numbers, enums and structs of them (lists and optionals travel through `to_value`, no control edits them); its graph is built apart, in C++26.
- **毕业条件**：every tier-1 row builds and tests it.

## hanim.scene

包：`sunrisepeak.hanim.scene` · [README](../../modules/projects/hanim/modules/scene/README.md)

- **目标**：every 3D property an animation writes reaches mrender's scene, seekable to the bit, traced from a pixel to its channel.
- **现状**：node placements (a child within its parent), material parameters and a camera's view from a frame, headless on the CPU reference; the same moment the same bytes, a pixel traced to the part and its channels ([scene_test](../../modules/projects/hanim/modules/scene/tests/scene_test.cpp)).
- **差距**：morph weights are carried, not drawn (mrender's mesh pass has no morph targets); lights are not bound; one consumer (its test).
- **局限**：a node is one part; a part's placement is absolute in its parent's (no layering of placements across parts); `frame.at` names the mesh pass's draw, the draw its instance.
- **毕业条件**：morph targets drawn by mrender's mesh pass, lights bound, a second consumer (Meng Studio's 3D stage), a GPU frame of the same moment held to the CPU reference.

## hanim.math

包：`sunrisepeak.hanim.math` · [README](../../modules/projects/hanim/modules/math/README.md)

- **目标**：the mathematical pictures of an explanatory video (Manim's `Axes`, `NumberPlane`, graphs, fields) as objects of hanim's one engine, seekable to the bit, with formulas that morph by structure.
- **现状**：six objects and formulas headless, drawn by the CPU reference through hanim's bridge ([math_test](../../modules/projects/hanim/modules/math/tests/math_test.cpp), [formula_test](../../modules/projects/hanim/modules/math/tests/formula_test.cpp)); the graph within its tolerance, broken at poles; formulas written in and morphed by structure.
- **差距**：no labels on the axes yet; no 3D; no document kind in the studio (F7); a term that moves to another address (beyond a group of one becoming a group) fades instead of moving.
- **局限**：a curve's tolerance is checked at its probes (a quarter, 0.38, the middle, three quarters of each chord), not proved; an arrow is a part (a field of 4096 at most).
- **毕业条件**：formulas and labels, the studio's `graph` documents, a second consumer.

## meng.particles

包：`meng.particles` · [README](../../modules/projects/meng/modules/kernel/particles/README.md)

- **目标**：flying matter (sparks, drops, grit) under the standard laws, on the CPU reference and, bit for bit where it holds authority, on the GPU (D-184).
- **现状**：CPU: gravity, drag, collision against triangles, ageing; touching by position-based dynamics (sand heaps, water runs flat, oil comes up through water); each particle an instance of matter beside its neighbours and the air; an agent's subject under the matter contract's suite.
- **差距**：no GPU path; magnitudes not checked against hand physics; Glade the one work that uses it, beside meng.dynamics' `rigid3-scene` (Quay's fire is mrender.particle's, a picture).
- **局限**：one thread on the CPU; no curl noise or force fields; touching steps in substeps of at most a quarter of the smallest size.
- **毕业条件**：a contract suite on every tier-1 row, a second consumer, the magnitudes within tolerance.

## meng.field

包：`meng.field` · [README](../../modules/projects/meng/modules/kernel/field/README.md)

- **目标**：the ambient carrier of matter — air, heat, wetness and wind — giving physical magnitudes under the same laws as the other carriers, on the CPU reference and the GPU.
- **现状**：the sparse lattice of 8³ blocks, buoyancy, semi-Lagrangian advection, a fixed count of pressure iterations; Glade the one work that uses it, beside meng.dynamics' `rigid3-matter`.
- **差距**：no radiation (R11b's P1 channel); magnitudes not checked against hand physics; no GPU path.
- **局限**：a coarse grid (1 m cells); bodies do not block the wind; a cell is one instance of matter (its heat capacity not by its volume); the CPU only.
- **毕业条件**：R11's magnitudes within tolerance, a contract suite run on every tier-1 row, a second consumer.

## meng

包：`meng.cli` · [README](../../modules/projects/meng/apps/meng/README.md)

- **目标**：(plan §4.5, RC3.10): the toolchain's whole is one entry and one workbench: each project's toolkit reached the same way alone or composed, and the cross-project tools (the inspector) here as compositions.
- **现状**：the unified command and MCP server over the linked toolkits, and the toolkits a project offers (gongfu's studio, Meng Studio's `mstudio`) found at run time and run as their own programs; the Inspector composed here. Live Design's composition of the interface's and hanim's design adapters in one workspace is Meng Studio's (`mstudio.workspace`, D-294), as the designer is.
- **差距**：the workbench (an omui application composing the toolkits' panels and the workspace's history); the workspace reached through `meng` as operations; the interface's live script sources (the player's) as an adapter beside the view documents'.
- **局限**：nothing of its own beyond the wiring: a toolkit neither linked into it nor offered by the project is not reachable through it; an offered toolkit runs as its own program, so `subjects`, `find`, `describe`, whole names and `meng mcp` cover the linked ones only (an offered one is named when an operation is not found).
- **毕业条件**：the workbench, with a headless case that drives every toolkit through one session.

## meng.audition

包：`meng.audition` · [README](../../modules/projects/meng/modules/audition/README.md)

- **目标**：audition any automated property of any track (gain, pan, a filter's cut-off) against the track's own sounds, beside the timeline it came from.
- **现状**：one clip's keyed gain on a real bus under a reference tone; the view's frames, sheet, animation and report; the sound the same at any observation rate.
- **差距**：one property (gain), a reference tone rather than the track's sounds, whole seconds 1–10.
- **局限**：a bounded tool, not a resampler or a scene player; sample rates 8–192 kHz.
- **毕业条件**：the track's own sounds and any automated property, reached from the timeline editor.

## gongfu

包：`gongfu`, `gongfu.data`, `gongfu.present2d`, `gongfu.rules`, `gongfu.studio`, `gongfu.devtools` · [README](../../modules/projects/gongfu/README.md)

- **目标**：a fighting framework at the level of the best (side by side with Street Fighter 6 on hit feel, readability and rollback), characters as data.
- **现状**：the core is deterministic in fixed point — 10,000 random-depth rollbacks byte-identical; characters compile from data with diagnostics at line and column; seven fighters play in the fighting work from the keyboard, a gamepad or an agent; a match is a game of meng.runtime, which an agent plays through on a person's tier.
- **差距**：presentation (supers, hit impact, interface) is behind SF6 in the side-by-side; drawing is 2D only; agents as remote rollback opponents are not done.
- **局限**：one playfield — a flat floor between two walls (`stage_width`), the work's six stages pictures over it — and 2D; no network transport (meng.net has none).
- **毕业条件**：two characters play a whole match from the release's packages; an agent plays one at a person's tier; the match's contract runs green on every tier-1 row; the SF6 comparison at par on hit feel and readability.

## mlibs.shape — a part drawn flat and given a thickness: a constrained sketch, combined regions, a plate with named faces

包：`mlibs.shape` · [README](../../modules/base/shape/README.md)

- **目标**：a parametric part as a program's own data — the same from a sketch to a plate to a file, its faces named for a person and an agent to point at — and the contracts (`geom::Shape`, names, regions, steps) that a kernel of solids is later given to.
- **现状**：the library above, headless; a sketch of 52 elements under 100 constraints solved as it is dragged in 0.23 ms (release, 2026-12-23, the development machine under other builds, each drag the best of three); areas and volumes to 10⁻⁹ of their closed forms.
- **差距**：no reference dimension (one measured and shown, not solved for). Meng Studio's parts ([mstudio.part](../../modules/projects/mstudio/modules/part)) keep these as `part@1` documents, with an operation catalog and a viewport that picks faces by name.
- **局限**：one thickness for the whole part; no solids combined with one another, fillets, chamfers, NURBS, assemblies or drawings (a kernel's, to come through `geom::Shape`); sketches draw lines, arcs and circles, Béziers come only as regions; a conflict is found by leaving constraints out in turn, so naming it takes several solves for each constraint of the part; that constraints cannot all hold is told by the solves not getting there from any of their starts, not proved.
- **毕业条件**：a second consumer besides Meng Studio's parts, and reference dimensions.

## mstudio.part — parts designed in Meng Studio: a constrained sketch and a thickness, by people and agents alike

包：`mstudio.part` · [README](../../modules/projects/mstudio/modules/part/README.md)

- **目标**：a part designed by an agent from the catalog alone and by a person in the viewport, the same operations, every change undone as it was.
- **现状**：the document, the service and the designer ([plugin](../../modules/projects/mstudio/modules/plugins/part)): an agent's four-hole plate from the catalog alone ([service_test](../../modules/projects/mstudio/modules/part/tests/service_test.cpp)), a person's hole chosen and resized in the viewport ([part_designer_test](../../modules/projects/mstudio/apps/mstudio/tests/cli/part_designer_test.cpp)).
- **差距**：outlines drawn by hand in the designer; the Web page.
- **局限**：one thickness for a part; no solids combined with one another, fillets, chamfers, NURBS, assemblies or drawings.
- **毕业条件**：outlines drawn by hand, the Web page, and a second user of the parts.

## mstudio.workspace

包：`mstudio.workspace` · [README](../../modules/projects/mstudio/modules/workspace/README.md)

- **目标**：a workspace of every domain a work has (interface, animation, a game's data), reached through Meng Studio's verbs and its workbench.
- **现状**：two domains in one workspace, headless; the composition keeps the adapters' contract (meng.agent.sources@1) itself ([workspace_test](../../modules/projects/mstudio/modules/workspace/tests/workspace_test.cpp)).
- **差距**：the workspace reached as operations of a running program; the interface's live script sources (the player's) beside the view documents'; the workbench.
- **局限**：two domains only, both of documents on disk; the interface's domain is its view documents, not a running application's scripts.
- **毕业条件**：the workspace served as operations in the development player, with a headless case that designs a UI and an animation through them.

## mstudio-page

包：`mstudio.page` · [README](../../modules/projects/mstudio/apps/mstudio-page/README.md)

- **目标**：the desktop workbench's acceptance cases, in Chromium, Firefox and WebKit.
- **差距**：one program with every domain; Firefox and WebKit are looked at by hand, no test runs them.
- **局限**：a browser that keeps no files (WebKit's private browsing) opens the project for the visit alone, and the bar says what is not saved and why; one project a page; a page takes no connections, so it follows a project and never shares one; no plugin is installed in a page yet.
- **毕业条件**：the page's test in the three engines, an agent without a skill doing a task through its endpoint, and the frame bound of the weaker machines (D-187) held in Chromium.

## 格斗游戏 — the fighting game

包：`showcase.fighting`, `showcase.fighting.headless` · [README](../../showcase/fighting/README.md)

- **目标**：a fighting game of top independent quality, side by side with Street Fighter 6 (2D against 3D the only allowance).
- **现状**：seven fighters, title and select screens, six home stages, training mode with boxes and a frame meter; gongfu's deterministic rollback core underneath; the fight on its own at the runtime, played through by an agent on a person's tier (`headless`).
- **差距**：supers, hit impact and the interface fall short of SF6 in the side-by-side; the art pipeline covers Mo fully, the others in part.
- **局限**：gongfu's (one playfield, 2D; no play over a network); from the keyboard, a gamepad or an agent, two at one machine.
- **毕业条件**：gongfu's graduation (its README), and the work's own: installed from the release and played for a match (a round is played headless now; the release's packages are RC3's), an agent that wins at a person's tier (one plays through now and loses to the computer), the SF6 table at par.

## Glade

包：`showcase.glade.headless` · [README](../../showcase/glade/README.md)

- **目标**：emergence of the class of an open-world sandbox (side by side with a comparable scene of Breath of the Wild, T5.8f): fire, water, wind, ice and lightning answering by the laws, every answer explainable.
- **现状**：the simulation (T5.8a) — terrain, carriers in one state that is a value, the seven verbs as causes; the game at the runtime (T5.8b): an agent reading only the view meets three of the four goals by trying the hand on branches (3 branches), each answer back to the hand (`glade.headless`).
- **差距**：magnitudes are not yet physical — a struck 56 kg iron rod cools in about 1 s where m·c/(h·A) is about 35 min, a 115 kg block of ice melts in 1.6 s by a campfire (R11: capacity by mass alone, every pair's weight 1, no radiation); burning has no energy balance; an answer that came through the air stops there (the air's own record is not linked into the chain); no picture, sound or window yet (T5.8c–e); the storm goal is not met (a struck rod's heat is R11's).
- **局限**：one valley; CPU only.
- **毕业条件**：T5.8c–e done; the storm goal met; R11's magnitudes within a stated tolerance of hand calculation; one headless check on every tier-1 row.

## Swarm

包：`showcase.swarm.headless`, `showcase.swarm.window` · [README](../../showcase/swarm/README.md)

- **目标**：a game an agent makes from one prompt on the engine, as good as one made by hand (T2.8).
- **现状**：the rules, the runtime, the program over lines, and a window that draws the arena (`swarm::picture`) and is played by a person; the one-prompt run took 538 s and 55 turns.
- **差距**：no sound, one arena, no aiming with a gamepad's right stick (the gun keeps where the pointer last pointed); the prompt not yet run on another engine side by side.
- **局限**：one player; the arena drawn on the CPU from the state each frame.
- **毕业条件**：sound from the game's events (as Kiln's), the gamepad's aim, and the side-by-side run.

由仓库工具（mlibs.devtools）的 `docs` 命令从实验包的 README 生成，不要手改。
