# The games

Each work below has a README with its picture, commands and packages. This page holds what they play like.

## Quay

A watchkeeper on a harbour at night, in the rain, lights the beacon at the end of the breakwater before the tide covers it. Rusted wardens patrol between the containers and find people only by what they hear and see. The first person view is a 3D rigid world (`meng.dynamics`' rigid3, Jolt under its contract) with the watchkeeper its character; wardens walk a navigation mesh (`meng.nav`).

- **The second night** (`quay --stage second-night`): two lookouts sweep the quay from masts. A searchlight cannot fire: caught in its beam, it holds the beam and sounds a horn, and a warden that hears it goes where the beam falls. A shot puts the lamp out. The beacon has no power until two fuse boxes are on. There is a fifth warden.
- **A gamepad** plays both nights: left stick walks, right stick looks, right trigger or R1 fires, A jumps, X works, left stick pressed runs. A recording names its level and replays bit for bit.
- **How a warden knows.** It never reads where the watchkeeper is. Each step's noises reach it by the rule of `meng.audio.space`'s `reach`, which the player's speakers follow too: distance, and each container surface on the way letting 0.15 by and dulling it above 800 Hz. A noise above −58 dB of full is heard; it turns the warden toward where it seems to come from, at most 25 m away. It sees within 28 m and 65° of its facing, when a ray to the watchkeeper's head meets nothing.
- **An agent as a person.** At the `human` tier it has a tenth of a second's reaction, ten actions a second and `quay::observe`'s view only: what the watchkeeper sees and hears, never where anything is. The playtest tries seven headings a half second, each on a `world.branch` a second and a half ahead. On the harbour it lights the beacon at 27.4 s; with a container dropped across the breakwater (`level::flawed`) it stops short and says why.
- **One tree, two views.** The picture and the person's view are drawn from one state by different means, and a test holds them to each other: every warden the person is shown has pixels, and every warden drawn clearly is shown.
- **The frame on the Web** is timed by `web_frame_test.js`, built from `showcase.quay` for wasm and run in headed Chromium with WebGPU:

```sh
mcpp test --target wasm32-emscripten --profile wasm-browser -p showcase.quay --no-run
mlibs-devtools gpu --real -- omui-devtools browser --headed --chrome "$(command -v playwright-chromium)" --timeout 600 \
  --flag=--enable-features=Vulkan --flag=--use-angle=vulkan --flag=--ignore-gpu-blocklist -- target/wasm32-emscripten/*/bin/showcase.quay.picture/web_frame_test.js --require-webgpu
```

## Widget breakout

《组件打砖块：闹鬼的设置》: the Settings panel is haunted and every control works. The bricks are real openmui components placed by its layout; a switch the ball flips is flipped, and the semantic tree says so. Charge Brightness and it fires a beam; switch off Do Not Disturb and the shield round the core opens.

A run is five short rooms and three balls. A room's core is its power button. Between rooms one of two contraptions is taken into the rest of the run; its TypeScript can be opened, changed and reloaded.

| Room | Style | What is new |
|---|---|---|
| 1 勿扰 Do Not Disturb | glass | aim the launch; a switch opens the shield |
| 2 亮度 Brightness | neon | capacitors: a full slider fires a beam along its row |
| 3 云 The Cloud | ink | kickers send the ball up into a chamber of files; the camera pulls back |
| 4 深色模式 Dark Mode | retro | only ball and paddle are lit; X-ray shows what hides; a gate opens two seconds in seven |
| 5 同步 Sync | liquid | a copilot plays a top paddle; orders it takes; alternate returns charge a duet beam |

- **The chain** is all that the ball sets going after leaving the paddle. Return it and three or more are banked as sparks. 100 sparks rewind 2 seconds (hold R), taking back what was banked; the abandoned shot stays as a ghost. Moving the paddle at contact gives spin.
- **Keys:** pointer or arrows (A, D) move; Space or click launches; R rewinds; X scans; Z shows a tall room whole; 1 to 4 order the copilot or take a contraption; Tab opens the inspector (roles and ids, tree changes, checksum); Enter goes on.
- **Sound.** Each brick sounds like its component, a chain climbing an A major pentatonic; the theme (`music/haunt.ts`) gains parts as play grows tense. The tests render a run to the sample, pin it, and hold the level of fifteen seconds (peak −1.0 dBFS, RMS −16.2 dBFS).
- **Agents** play through the field's actions (`launch`, `aim`, `move_to`, `step`, `rewind`, `order`, `choose`) and, on its own, through `world.*`. The tests play every room with a planning bot and a catching bot.

## Swarm

A top-down shooter: the arena is 96 × 54 units at 120 steps a second; the player moves at 30 units a second; with the button held a bullet leaves every tenth of a second at 120 units a second. Wave *n* has 2 + 2*n* enemies (at most 40), all from one side, at 14 + *n* units a second (at most 26, always slower than the player), worth 10*n* each. A touch costs a life and removes the enemy; with none of three left the game is lost.

The state is plain data: enemies and bullets in one block of entities (`meng.world`), the player, the wave and a random stream, so a copy is a branch and the checksum is the same for the same play.

What the engine did not have, substituted inside the member:

- `mlibs.math`'s `Vec2` has no `length` or `normalize`; the game uses `std::sqrt(dot(v, v))`, whose bits are the same everywhere.
- A component holding a `Vec2` has to vouch for `no_padding` itself.
- `mlibs.geom` has no public circle overlap test for a game's use; the two tests are squared distances.
- `world.step` says `over`, not why; the view's `outcome` says it.
