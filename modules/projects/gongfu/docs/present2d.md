# Drawing a match in 2D

`gongfu.present2d` draws a match into omui's display list, by its CPU reference renderer or its GPU renderer. Every picture is a pure function of the match's state and the events kept by frame; its trigonometry is hanim's deterministic functions.

## A look

A look (`*.look.gongfu.toml`, `read_look` / `write_look`) is palettes of named slots (one for each side), a skeleton (bones with a joint on their parent, a length and a rest angle), vector parts (capsules, ellipses, polygons, outlines behind them), clips keyed by frame with hanim's easing, and impact profiles. Every problem is reported at once with its line and column, and a misspelt word gets the nearest right one. What `write_look` writes reads back as itself.

The clip is what the fighter does: its move by name, else its mode. A move's clip is read at the move's frame, a stun's at the frames it has taken, the rest at the match's frame; the fighter facing left is the mirror. The camera keeps both fighters in view, zooming as they part and following a jump.

## Impacts and cinematics

A hit names an impact profile: shake, punch in, flash, a spark (`rays`, `ring`, `splash`, `shards` or `bolt`), sounds and rumble. Blocks, throws and K.O.s use the look's own profiles. The scatter of a spark is a hash of its event, so it is the same after a rollback.

A level 3's cinematic (`[cinematic.<move>]`) is a timeline keyed by the lock's frame: what each fighter plays, the camera's keys, backdrops, flashes, quakes, rings and cut-ins. The bodies meet: paths place each fighter, turns face them the other way, holds keep the defender at a bone of the attacker, each hit asks the defender for a reaction, and afterimages trail. A stop stands time still.

Set pieces (panes) are drawn by their owner's look as glass or art; clones and rewinds are tinted; a mark's effect plays where it stands.

## Lining up

An overlay drawn over the frame (training's boxes) lines up through `view_camera` (the camera the frame was drawn with, shake included) and `on_picture`.

[present2d_test](../modules/present2d/tests/present2d_test.cpp) pins display lists and CPU pixels of frames on GCC and LLVM and draws a frame again after a rollback, byte for byte.
