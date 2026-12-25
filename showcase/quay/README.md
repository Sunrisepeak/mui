# showcase.quay

A watchkeeper on a harbour at night, in the rain, has to light the beacon at the end of the breakwater before the tide covers it, past rusted wardens that find people only by what they hear and see.

![The harbour from where the watchkeeper starts: containers in the rain, a lamp on its post, the beacon far off, the rifle (the CPU reference, drawn headless)](media/harbour.png)

| Part | What |
|---|---|
| [src/sim](src/sim) | the harbour as a 3D rigid world, wardens on a navigation mesh, shots, tide and beacon; a pure function of the state and the step's actions, so a copy is a branch |
| [src/headless](src/headless) | Quay as `meng.runtime` plays it, with no omui; what a person is shown is what the watchkeeper sees and hears |
| [src/picture](src/picture), [src/sound](src/sound) | the night drawn by `mrender.mesh` (CPU reference, device held to it) and heard from the watchkeeper's ears |
| [window](window) (`showcase.quay.window`) | Quay in a window on the desktop and the Web: W A S D, mouse, left button, Space, E, Shift, or a gamepad |
| [play](play) (`showcase.quay.play`) | `quay-play`: the signature shot and a recording's replay on this machine's device |

```sh
mcpp test -p showcase.quay          # simulation, person's view, agent's game, picture, sound
mcpp test -p showcase.quay.window   # played in a window; its recording is the same bits
mcpp test -p showcase.quay.play     # the device held to the CPU reference
```

`quay --stage second-night` adds searchlights, fuse boxes and a fifth warden. How the wardens know, how an agent plays as a person and how the frame is timed on the Web are in [docs/works.md](../docs/works.md). The side-by-side comparison of the game is not done.

## Agent surface

- **Subject and addresses:** the runtime's `world` (`meng.world@0.1`); `describe` gives the game, its twelve controls and two first tasks.
- **Observation:** `world.observe` and `world.state`: the person's view at `human`; places, minds and the hash at `assist`.
- **Operations and effects:** `world.act`, `world.step`, `world.seek`; `world.branch` previews on a copy.
- **Causes and authority:** the state records what each warden saw and heard; the tier decides what an agent is shown and how fast it acts.
