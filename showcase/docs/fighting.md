# The fighting game

`fighting` is gongfu's match on omui's stage: two fighters at 60 frames a second, from the keyboard, a gamepad or an agent, drawn in 2D by `gongfu.present2d`. Its working title is 拳意. How it was made is in [the dev story](../fighting/dev-story.md).

## Fighters and stages

Seven fighters, chosen on the select screen or by the stage's `player1` and `player2` properties: Kata, the training fighter; 墨 (Mo), ink brush-staff keep-away; 霓 (Ni), street rushdown; 璃 (Li), glass set-ups with panes; 岳 (Yue), throws and armour; 刻 (Ke), rewinds and a clone; 坤 (Kun), Bajiquan's close bursts on a dancer's footwork.

Fighters are files built into the program, in the formats a mod would use: `<name>.fighter.gongfu.toml` (what it does, `gongfu.data`), `<name>.look.gongfu.toml` (looks, hit feel, sounds, `gongfu.present2d`) and `<name>.boxes.gongfu.toml` (hurtboxes, baked by `gongfu-studio bake`; a stale one fails the build). A file that does not read appears in the stage's semantic value with its line and column.

Six home stages are five painted layers placed by parallax (far, back wall, floor, end props, foreground), each with a theme in `music/`. `gongfu-studio stage` previews one.

## A match

- **Title and select.** 对战 (versus) or 训练 (training). Each player moves a cursor over the roster; both ready, the VS moment, then the fight. An agent uses the screen's `move`, `confirm` and `back` actions.
- **Versus is best of three** (the stage's `rounds`); a K.O. or the clock ends a round. The results offer 再战 · REMATCH or 选人 · FIGHTERS (`rematch`, `leave` for an agent).
- **The computer** (the stage's `cpu`, `cpu_level`, `gongfu.ai`) sees the other side a moment late, guards, answers jumps and punishes; level 1 is forgiving, 3 quick. A round plays the same every time.
- **By turns** (`turn_frames`, `turn`): the match stands until each player that is not the computer has said what it holds for the next turn's frames (a pad, or pads a frame each, `2,3,6LP`), then plays them and answers with what happened.
- **Pause** (Esc, a pad's start): resume, restart, or back to the select screen.
- **The clock** is the runtime's: a late frame catches up; a stall of more than four frames is skipped. Headless, a second is exactly 60 frames. While paused, `step` plays one frame.

## Agent actions

`press` holds a pad in numpad notation (`6`, `2LK`, `5LP+LK`) until the next press; `release` returns the keyboard. The stage's semantic value is the match: frame, seconds left, and each fighter's name, health, combo, position and state (`idle`, `walk_forward`, `5LP`, `hitstun`, ...).

## Training

`mode = "training"` adds, from `gongfu.training`: push, hurt, throw and active hit boxes aligned with the camera; a frame meter of each player's last 80 frames; input history; readings (startup, frame advantage, combo hits and damage); state save and load; recording a player and replaying it looped; a move's demonstration (`demo = "5HP"`, `demo_guard`, `demo_frame`). The values are in the semantic value's `training`.

## The picture and the sound

The HUD is black lacquer, gold leaf and a red seal, its art cut by `gongfu-studio` (`hud/`): portraits, textured health with draining damage, posture, the super meter, the clock, combo counts and calls. It is a pure function of the match, so a rollback draws it again the same.

Each impact profile names its sounds (attack, body, tail) from `sounds/fight.ts`: shared thuds and blocks and each fighter's own. Sounds play on the simulation's frame, panned by place and louder for more damage. Voices and the announcer are CC0 recordings ([voice](../fighting/voice/README.md)) played through `meng.audio`. Offline, each sound starts on its frame's sample, so a match's sound is as determined as its pixels. With `--quiet` or headless nothing is heard.

## Features of the package

- `arenas` (default): the stages, their painted layers, their music and the announcer, about 4 MB of the program. Without it the stage tables are empty; training's plain room works.
- `art-later` (off, Web only): the fighters' pictures (4 MB) are left out of the program and fetched after the first frame, then taken by `arrive_art`.

## Tests

`tests/match/fighting_test.cpp` (roster, clock, keyboard, pause, agent actions, training readings, state save and replay, pinned frames, 墨's frame data against its design table), `select_test.cpp` (menus and pinned pixels), `sound_test.cpp` (pinned sound). The fight on its own is tested by `showcase.fighting.headless`.
