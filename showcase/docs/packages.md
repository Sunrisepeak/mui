# showcase's packages

One row a package, with its label (`maturity` in its manifest). A work with a `headless` member keeps its rules and simulation there, with no window; the window and the device are other members, because a program with a command line or a window is for the native systems only, and `headless` also builds for the Web.

## Works

| Package | Label | What it is |
|---|---|---|
| [showcase.quay](../quay) | preview | Quay's deterministic simulation (a watchkeeper, wardens that hear and see, the beacon before the tide) and the game an agent plays |
| [showcase.quay.window](../quay/window) | preview | Quay in a window, played by keys, mouse or gamepad, drawn on the host's device and heard; on the desktop and the Web |
| [showcase.quay.play](../quay/play) | preview | `quay-play`: the signature shot on the machine's device, a window's recording replayed; the device held to the reference |
| [showcase.kiln](../kiln) | preview | Kiln's deterministic simulation (Mui, a wand, a world of matter with rigid bodies) and the game an agent plays |
| [showcase.kiln.window](../kiln/window) | preview | Kiln in a window (keys, mouse, gamepad) and `kiln-play`, the game over lines |
| [showcase.widget_breakout](../widget-breakout) | preview | A breakout over a haunted Settings panel of real omui components, played by a person or an agent |
| [showcase.widget_breakout.headless](../widget-breakout/headless) | preview | The breakout's deterministic simulation, rewindable, with no interface in its closure |
| [showcase.promo_video](../promo-video) | preview | openmui's film: every shot a live scene, the film a timeline, rendered deterministically and checked against its acceptance |
| [showcase.fighting](../fighting) | experimental | The fighting game: gongfu's deterministic rollback match on omui's stage, with a training mode |
| [showcase.fighting.headless](../fighting/headless) | experimental | The fight on its own: a match of the work's fighters as a game the runtime steps, rewinds and branches |
| [showcase.glade.headless](../glade/headless) | experimental | Glade on its own: a valley of matter poked by a few verbs, rewindable and explained, played by an agent |
| [showcase.swarm.headless](../swarm/headless) | experimental | Swarm's rules as a game the runtime steps, rewinds and branches, with no interface |
| [showcase.swarm.window](../swarm/window) | experimental | Swarm in a window and `swarm-play`, the game over lines |

## Benchmarks and tools

| Package | Label | What it is |
|---|---|---|
| [showcase.bench](../../tests/bench) | stable | The framework's benchmarks and the gate made of them: frame costs, pieces alone, reports, budgets |
| [showcase.bench.competitors](../../tests/bench/competitors) | stable | Our engines beside the best of each field, natively and as WebAssembly, with the method and the numbers |
| [showcase.bench.competitors.apps](../../tests/bench/competitors/apps) | stable | omui's side of the application comparisons beside Slint, Flutter and NSH |
| [showcase.bench.formula](../../tests/bench/competitors/formula) | stable | hanim's side of the formula animation compared with Manim's |
| [showcase.devtools](../tools/devtools) | preview | `showcase-devtools`: the repositories' common commands and the benchmarks |
