# Experimental

What ships in 0.1 labelled experimental (D-199): it builds on every tier-1 platform and one headless check shows that it holds, but it is short of its own target, which stands. Nothing stable or preview depends on it. Each entry is its README's Experimental section: the target, where it is now, the gap, its limits and what graduates it to preview.

## omui.reflect

Packages: `omui.reflect` · [README](../../modules/projects/omui/modules/reflect/README.md)

- **Target**: forms and inspectors from C++ types with no contract written, once C++26 reflection is in the toolchains every tier-1 row builds with.
- **Now**: `form(signal)` and its controls, `to_value` and `from_value`, `fields<T>()`, verified in standalone graphs only. Inside openmui's graph GCC 16.1 does not build it (V-08, above); `omui-devtools check reflect` builds the smallest graph with the conflict, warns while it fails, and runs the suite once it builds.
- **Gap**: the basic gate itself, for a reason outside the project: no tier-1 toolchain builds C++26 reflection beside C headers (GCC 16.1: V-08; Clang 23 has no `-freflection`), so it builds on no row and its one headless check, the suite, waits; nothing else depends on it.
- **Limits**: a form edits strings, bools, numbers, enums and structs of them (lists and optionals travel through `to_value`, no control edits them); its graph is built apart, in C++26.
- **Graduation to preview**: every tier-1 row builds and tests it.

## hanim.scene

Packages: `sunrisepeak.hanim.scene` · [README](../../modules/projects/hanim/modules/scene/README.md)

- **Target**: every 3D property an animation writes reaches mrender's scene, seekable to the bit, traced from a pixel to its channel.
- **Now**: node placements (a child within its parent), material parameters and a camera's view from a frame, headless on the CPU reference; the same moment the same bytes, a pixel traced to the part and its channels ([scene_test](../../modules/projects/hanim/modules/scene/tests/scene_test.cpp)).
- **Gap**: morph weights are carried, not drawn (mrender's mesh pass has no morph targets); lights are not bound; one consumer (its test).
- **Limits**: a node is one part; a part's placement is absolute in its parent's (no layering of placements across parts); `frame.at` names the mesh pass's draw, the draw its instance.
- **Graduation to preview**: morph targets drawn by mrender's mesh pass, lights bound, a second consumer (Meng Studio's 3D stage), a GPU frame of the same moment held to the CPU reference.

## hanim.math

Packages: `sunrisepeak.hanim.math` · [README](../../modules/projects/hanim/modules/math/README.md)

- **Target**: the mathematical pictures of an explanatory video (Manim's `Axes`, `NumberPlane`, graphs, fields) as objects of hanim's one engine, seekable to the bit, with formulas that morph by structure.
- **Now**: six objects and formulas headless, drawn by the CPU reference through hanim's bridge ([math_test](../../modules/projects/hanim/modules/math/tests/math_test.cpp), [formula_test](../../modules/projects/hanim/modules/math/tests/formula_test.cpp)); the graph within its tolerance, broken at poles; formulas written in and morphed by structure.
- **Gap**: no labels on the axes yet; no 3D; no document kind in the studio (F7); a term that moves to another address (beyond a group of one becoming a group) fades instead of moving.
- **Limits**: a curve's tolerance is checked at its probes (a quarter, 0.38, the middle, three quarters of each chord), not proved; an arrow is a part (a field of 4096 at most).
- **Graduation to preview**: formulas and labels, the studio's `graph` documents, a second consumer.

## meng.particles

Packages: `meng.particles` · [README](../../modules/projects/meng/modules/kernel/particles/README.md)

- **Target**: flying matter (sparks, drops, grit) under the standard laws, on the CPU reference and, bit for bit where it holds authority, on the GPU (D-184).
- **Now**: CPU: gravity, drag, collision against triangles, ageing; touching by position-based dynamics (sand heaps, water runs flat, oil comes up through water); each particle an instance of matter beside its neighbours and the air; an agent's subject under the matter contract's suite.
- **Gap**: no GPU path; magnitudes not checked against hand physics; Glade the one work that uses it, beside meng.dynamics' `rigid3-scene` (Quay's fire is mrender.particle's, a picture).
- **Limits**: one thread on the CPU; no curl noise or force fields; touching steps in substeps of at most a quarter of the smallest size.
- **Graduation to preview**: a contract suite on every tier-1 row, a second consumer, the magnitudes within tolerance.

## meng.field

Packages: `meng.field` · [README](../../modules/projects/meng/modules/kernel/field/README.md)

- **Target**: the ambient carrier of matter — air, heat, wetness and wind — giving physical magnitudes under the same laws as the other carriers, on the CPU reference and the GPU.
- **Now**: the sparse lattice of 8³ blocks, buoyancy, semi-Lagrangian advection, a fixed count of pressure iterations; Glade the one work that uses it, beside meng.dynamics' `rigid3-matter`.
- **Gap**: no radiation (R11b's P1 channel); magnitudes not checked against hand physics; no GPU path.
- **Limits**: a coarse grid (1 m cells); bodies do not block the wind; a cell is one instance of matter (its heat capacity not by its volume); the CPU only.
- **Graduation to preview**: R11's magnitudes within tolerance, a contract suite run on every tier-1 row, a second consumer.

## meng

Packages: `meng.cli` · [README](../../modules/projects/meng/apps/meng/README.md)

- **Target**: (plan §4.5, RC3.10): the toolchain's whole is one entry and one workbench: each project's toolkit reached the same way alone or composed, and the cross-project tools (the inspector) here as compositions.
- **Now**: the unified command and MCP server over the linked toolkits, and the toolkits a project offers (gongfu's studio, Meng Studio's `mstudio`) found at run time and run as their own programs; the Inspector composed here. Live Design's composition of the interface's and hanim's design adapters in one workspace is Meng Studio's (`mstudio.workspace`, D-294), as the designer is.
- **Gap**: the workbench (an omui application composing the toolkits' panels and the workspace's history); the workspace reached through `meng` as operations; the interface's live script sources (the player's) as an adapter beside the view documents'.
- **Limits**: nothing of its own beyond the wiring: a toolkit neither linked into it nor offered by the project is not reachable through it; an offered toolkit runs as its own program, so `subjects`, `find`, `describe`, whole names and `meng mcp` cover the linked ones only (an offered one is named when an operation is not found).
- **Graduation to preview**: the workbench, with a headless case that drives every toolkit through one session.

## meng.audition

Packages: `meng.audition` · [README](../../modules/projects/meng/modules/audition/README.md)

- **Target**: audition any automated property of any track (gain, pan, a filter's cut-off) against the track's own sounds, beside the timeline it came from.
- **Now**: one clip's keyed gain on a real bus under a reference tone; the view's frames, sheet, animation and report; the sound the same at any observation rate.
- **Gap**: one property (gain), a reference tone rather than the track's sounds, whole seconds 1–10.
- **Limits**: a bounded tool, not a resampler or a scene player; sample rates 8–192 kHz.
- **Graduation to preview**: the track's own sounds and any automated property, reached from the timeline editor.

## gongfu

Packages: `gongfu`, `gongfu.data`, `gongfu.present2d`, `gongfu.rules`, `gongfu.studio`, `gongfu.devtools` · [README](../../modules/projects/gongfu/README.md)

- **Target**: a fighting framework at the level of the best (side by side with Street Fighter 6 on hit feel, readability and rollback), characters as data.
- **Now**: the core is deterministic in fixed point — 10,000 random-depth rollbacks byte-identical; characters compile from data with diagnostics at line and column; seven fighters play in the fighting work from the keyboard, a gamepad or an agent; a match is a game of meng.runtime, which an agent plays through on a person's tier.
- **Gap**: presentation (supers, hit impact, interface) is behind SF6 in the side-by-side; drawing is 2D only; agents as remote rollback opponents are not done.
- **Limits**: one playfield — a flat floor between two walls (`stage_width`), the work's six stages pictures over it — and 2D; no network transport (meng.net has none).
- **Graduation to preview**: two characters play a whole match from the release's packages; an agent plays one at a person's tier; the match's contract runs green on every tier-1 row; the SF6 comparison at par on hit feel and readability.

## mlibs.shape — a part drawn flat and given a thickness: a constrained sketch, combined regions, a plate with named faces

Packages: `mlibs.shape` · [README](../../modules/base/shape/README.md)

- **Target**: a parametric part as a program's own data — the same from a sketch to a plate to a file, its faces named for a person and an agent to point at — and the contracts (`geom::Shape`, names, regions, steps) that a kernel of solids is later given to.
- **Now**: the library above, headless; a sketch of 52 elements under 100 constraints solved as it is dragged in 0.23 ms (release, 2026-12-23, the development machine under other builds, each drag the best of three); areas and volumes to 10⁻⁹ of their closed forms.
- **Gap**: no reference dimension (one measured and shown, not solved for). Meng Studio's parts ([mstudio.part](../../modules/projects/mstudio/modules/part)) keep these as `part@1` documents, with an operation catalog and a viewport that picks faces by name.
- **Limits**: one thickness for the whole part; no solids combined with one another, fillets, chamfers, NURBS, assemblies or drawings (a kernel's, to come through `geom::Shape`); sketches draw lines, arcs and circles, Béziers come only as regions; a conflict is found by leaving constraints out in turn, so naming it takes several solves for each constraint of the part; that constraints cannot all hold is told by the solves not getting there from any of their starts, not proved.
- **Graduation to preview**: a second consumer besides Meng Studio's parts, and reference dimensions.

## mstudio.part — parts designed in Meng Studio: a constrained sketch and a thickness, by people and agents alike

Packages: `mstudio.part` · [README](../../modules/projects/mstudio/modules/part/README.md)

- **Target**: a part designed by an agent from the catalog alone and by a person in the viewport, the same operations, every change undone as it was.
- **Now**: the document, the service and the designer ([plugin](../../modules/projects/mstudio/modules/plugins/part)): an agent's four-hole plate from the catalog alone ([service_test](../../modules/projects/mstudio/modules/part/tests/service_test.cpp)), a person's hole chosen and resized in the viewport ([part_designer_test](../../modules/projects/mstudio/apps/mstudio/tests/cli/part_designer_test.cpp)).
- **Gap**: outlines drawn by hand in the designer; the Web page.
- **Limits**: one thickness for a part; no solids combined with one another, fillets, chamfers, NURBS, assemblies or drawings.
- **Graduation to preview**: outlines drawn by hand, the Web page, and a second user of the parts.

## mstudio.workspace

Packages: `mstudio.workspace` · [README](../../modules/projects/mstudio/modules/workspace/README.md)

- **Target**: a workspace of every domain a work has (interface, animation, a game's data), reached through Meng Studio's verbs and its workbench.
- **Now**: two domains in one workspace, headless; the composition keeps the adapters' contract (meng.agent.sources@1) itself ([workspace_test](../../modules/projects/mstudio/modules/workspace/tests/workspace_test.cpp)).
- **Gap**: the workspace reached as operations of a running program; the interface's live script sources (the player's) beside the view documents'; the workbench.
- **Limits**: two domains only, both of documents on disk; the interface's domain is its view documents, not a running application's scripts.
- **Graduation to preview**: the workspace served as operations in the development player, with a headless case that designs a UI and an animation through them.

## mstudio-page

Packages: `mstudio.page` · [README](../../modules/projects/mstudio/apps/mstudio-page/README.md)

- **Target**: the desktop workbench's acceptance cases, in Chromium, Firefox and WebKit.
- **Gap**: one program with every domain; Firefox and WebKit are looked at by hand, no test runs them.
- **Limits**: a browser that keeps no files (WebKit's private browsing) opens the project for the visit alone, and the bar says what is not saved and why; one project a page; a page takes no connections, so it follows a project and never shares one; no plugin is installed in a page yet.
- **Graduation**: the page's test in the three engines, an agent without a skill doing a task through its endpoint, and the frame bound of the weaker machines (D-187) held in Chromium.

## 格斗游戏 — the fighting game

Packages: `showcase.fighting`, `showcase.fighting.headless` · [README](../../showcase/fighting/README.md)

- **Target**: a fighting game of top independent quality, side by side with Street Fighter 6 (2D against 3D the only allowance).
- **Now**: seven fighters, title and select screens, six home stages, training mode with boxes and a frame meter; gongfu's deterministic rollback core underneath; the fight on its own at the runtime, played through by an agent on a person's tier (`headless`).
- **Gap**: supers, hit impact and the interface fall short of SF6 in the side-by-side; the art pipeline covers Mo fully, the others in part.
- **Limits**: gongfu's (one playfield, 2D; no play over a network); from the keyboard, a gamepad or an agent, two at one machine.
- **Graduation to preview**: gongfu's graduation (its README), and the work's own: installed from the release and played for a match (a round is played headless now; the release's packages are RC3's), an agent that wins at a person's tier (one plays through now and loses to the computer), the SF6 table at par.

## Glade

Packages: `showcase.glade.headless` · [README](../../showcase/glade/README.md)

- **Target**: emergence of the class of an open-world sandbox (side by side with a comparable scene of Breath of the Wild, T5.8f): fire, water, wind, ice and lightning answering by the laws, every answer explainable.
- **Now**: the simulation (T5.8a) — terrain, carriers in one state that is a value, the seven verbs as causes; the game at the runtime (T5.8b): an agent reading only the view meets three of the four goals by trying the hand on branches (3 branches), each answer back to the hand (`glade.headless`).
- **Gap**: magnitudes are not yet physical — a struck 56 kg iron rod cools in about 1 s where m·c/(h·A) is about 35 min, a 115 kg block of ice melts in 1.6 s by a campfire (R11: capacity by mass alone, every pair's weight 1, no radiation); burning has no energy balance; an answer that came through the air stops there (the air's own record is not linked into the chain); no picture, sound or window yet (T5.8c–e); the storm goal is not met (a struck rod's heat is R11's).
- **Limits**: one valley; CPU only.
- **Graduation to preview**: T5.8c–e done; the storm goal met; R11's magnitudes within a stated tolerance of hand calculation; one headless check on every tier-1 row.

## Swarm

Packages: `showcase.swarm.headless`, `showcase.swarm.window` · [README](../../showcase/swarm/README.md)

- **Target**: a game an agent makes from one prompt on the engine, as good as one made by hand (T2.8).
- **Now**: the rules, the runtime, the program over lines, and a window that draws the arena (`swarm::picture`) and is played by a person; the one-prompt run took 538 s and 55 turns.
- **Gap**: no sound, one arena, no aiming with a gamepad's right stick (the gun keeps where the pointer last pointed); the prompt not yet run on another engine side by side.
- **Limits**: one player; the arena drawn on the CPU from the state each frame.
- **Graduation to preview**: sound from the game's events (as Kiln's), the gamepad's aim, and the side-by-side run.

Generated by the `docs` command of the repositories' tool (mlibs.devtools) from the experimental packages' READMEs; do not edit.
