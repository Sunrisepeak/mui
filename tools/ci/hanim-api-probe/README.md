# hanim authoring consumer

A project outside the repository whose one library dependency is `sunrisepeak.hanim` and whose source writes `import hanim;`: animation-first authoring through the public umbrella.

```cpp
auto animation = hanim::anim::morph(source, target).duration(600ms)
    .easing(hanim::ease::linear).with_effect(hanim::fx::blur(0, 8));
auto played = engine.play(animation);                       // or engine.prepare(animation, limits), then play
```

```sh
MCPP_JOBS=2 mlibs-devtools consumer hanim-api --output /tmp/hanim-api.report.xdef.json --keep-project
```

It checks, in dev and release with locked resolution:

- C++23 compilation and the package graph, rejecting UI, specification, renderer and RHI dependencies;
- cubic geometry, transforms, effect parameter order, seek, value reuse, live capture and frozen snapshots, nesting, source reset and legacy composition;
- stale, foreign and generation errors and resource lifetime; typed point paths with exact endpoints; property recipes, independent channels, retarget and restore; `plan` leases after release; `move_through` sampling.

The JSON report records commands, checks, toolchain, graph, compiled source hashes and lock hashes. It does not establish GPU performance, platforms or the whole catalog; the pixel side is [hanim-play](../hanim-play-consumer/README.md)'s. `--project <directory> --keep-project` reuses a previous incremental build.
