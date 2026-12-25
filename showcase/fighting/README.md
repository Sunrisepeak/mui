# 格斗游戏 — the fighting game

`showcase.fighting` is gongfu's deterministic match on omui's stage: two fighters at 60 frames a second from the keyboard, a gamepad or an agent, drawn in 2D by `gongfu.present2d`, with a training mode that shows every box and a frame meter. Its working title is 拳意.

![墨's level-3 super: the eyes cut-in, eight cuts of ink, the strike cut-in and the slam (drawn headless, the same on every platform)](media/mo-level-3.webp)

```sh
mcpp run -p showcase.fighting
mcpp run -p showcase.fighting -- --training
mcpp run -p showcase.fighting -- --fight kun,ni --computer 1 --computer-level 3   # straight into a fight
mcpp run -p showcase.fighting -- --fight kata,mo --turns 10 --serve               # by turns, for two agents
mcpp run -p showcase.fighting -- --headless --png fight.png
```

| | Directions | Punches (L M H) | Kicks (L M H) |
|---|---|---|---|
| Player 1 | W A S D | U I O | J K L |
| Player 2 | arrow keys | Insert Home PageUp | Delete End PageDown |

- Seven fighters (Kata, 墨, 霓, 璃, 岳, 刻, 坤) and six painted home stages; title and select screens.
- Versus is best of three, against a player or the computer; two agents play by turns.
- An agent holds a pad in numpad notation (`press`, `release`, `step`) and reads the match in the semantic value.

[headless](headless) (`showcase.fighting.headless`) is a match of the work's fighters as a game the runtime steps, seeks and branches with no omui. Fighters, screens, sound, HUD, training and tests are in [docs/fighting.md](../docs/fighting.md); how it was built is in [dev-story.md](dev-story.md).

## Agent surface

The stage's actions (`press`, `release`, `step`, `turn`, the screens' `move`, `confirm` and `back`) and its semantic value: the frame, the clock and each fighter's health, position and state. The fight alone is the runtime's `world` subject.

## Experimental

- **Target**: a fighting game of top independent quality, side by side with Street Fighter 6 (2D against 3D the only allowance).
- **Now**: seven fighters, title and select screens, six home stages, training mode with boxes and a frame meter; gongfu's deterministic rollback core underneath; the fight on its own at the runtime, played through by an agent on a person's tier (`headless`).
- **Gap**: supers, hit impact and the interface fall short of SF6 in the side-by-side; the art pipeline covers Mo fully, the others in part.
- **Limits**: gongfu's (one playfield, 2D; no play over a network); from the keyboard, a gamepad or an agent, two at one machine.
- **Graduation to preview**: gongfu's graduation (its README), and the work's own: installed from the release and played for a match (a round is played headless now; the release's packages are RC3's), an agent that wins at a person's tier (one plays through now and loses to the computer), the SF6 table at par.
