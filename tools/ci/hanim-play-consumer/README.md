# hanim playback consumer

A project outside the repository that depends by path on `sunrisepeak.hanim` (feature `agent`) and its bridge to mrender, without a window: the engine plays a triangle-circle-diamond fixture and the CPU reference draws real pixels.

```sh
mlibs-devtools consumer hanim-play --output /tmp/hanim-play.report.xdef.json --keep-project
```

The kept project's executable takes typed options, without a GUI:

```sh
mcpp run --locked --profile release -- --time 0.5 --region 80,40,160,160 --out /tmp/frame.png
mcpp run --locked --profile release -- --time 0.5 --retarget --out /tmp/retarget.png
mcpp run --locked --profile release -- --time 0.5 --bend 0.35 --out /tmp/curved.png
mcpp run --locked --profile release -- --agent-review --bend 0.35 --out /tmp/review.png
```

`--time` is in seconds of a one-second segment; `--viewport W,H` defaults to 320,240 and `--region X,Y,W,H` crops pixels; `--retarget` turns the pose at 0.7 s into a diamond; `--bend` adds a vertex path. Each PNG has a `.png.provenance.xdef.json` beside it.

The gate checks:

- dev and release built with `--locked`, the resolution and compile commands free of UI, specification, testing, site, host and SDK;
- pixels differing through the course, identical endpoints with and without bend, retarget continuity within 18/255 at the one-pixel contour boundary, crop sizes and PNG round trips;
- the Agent review: 61 frames per path through `hanim::control::Controller` under a shared authorization scope, then reverse replay, with refusals (read-only policy, dry run, foreign and revoked sessions, a denied capture that writes no file);
- a nested two-track, three-segment program through pause, seek, reverse, advance and release.

`--agent-review` is a validation host that creates a trusted development session; it accepts no grant from JSON and is not a server or the production policy. `--agent-deny-capture` allows seeking only (exit 3, no images). `--describe-control` prints the operation catalog. `--openas-package <directory>` validates an unpacked OpenAS binary artifact in place of the indexed dependency, without changing the repository's lock.

This is a fixed fixture, not an asset tool, and establishes no GPU performance.
