# meng.video.tool

The `video` command: films on exact frame and sample counts without a GUI, for people, agents and CI.

```sh
video render src/film.ts --out film.webm                     # VP9 and Opus; x.weba (the sound alone), x.y4m (a WAV beside it), x.wav, shots/{:05}.png or shots/
video still  src/film.ts#teaser --at 2.5 --out f.png         # one frame
video check  src/film.ts                                     # its problems at their lines, or its size, rate, frames and samples
video probe  intro.webm                                      # what a WebM, Y4M or WAV holds (a WebM decoded: frames and samples counted)
video timing --fps 30000/1001 --frames 5                     # each frame's first sample, length and start
meng video render hello.view.xdef.json --out shots/          # an omui view's frames, composed in by meng
meng video render bounce.animation.xdef.json --out bounce.webm # an animation document's, as long as it is, on every core
meng video render src/film.ts --out film.webm --device cpu    # a film of light on the CPU: the same bytes on every machine
```

A film seen through its look (bloom, a shutter, points of light) is drawn on the graphics card where there is one: `--device` is `auto`, `gpu` or `cpu`, and the answer says what drew it (`drawn_on`, and `no_device`: why no card did). What a card draws is held to the CPU's picture by mrender's suites — the same to the eye, not to the byte.

The command is the subject `video` behind the tool kernel's entries (meng.agent:host): records on standard output, a line each, the data first and the result last; exit 0 done, 1 failed (why, and the ways out), 2 arguments that make no request. `video mcp` offers the same operations to an MCP client. A film is what a module exports (`film({…})` of `"meng/video"`: its default, or the one named after `#`; read by `mlibs::xdef::content`) or a description's JSON: the sync card, PNG files, a view or an animation, with the sound track [meng.video](..) renders offline.

Films are meng.video's; the frames of an omui view are omui's (a view drawn on the headless host's clock). This package does not know omui (the layers go one way): a view's frames come through `Sources::view`, an animation document's (hanim's) through `Sources::animation` and the kinds' evaluator through `Sources::data`, which a composition fills — [meng](../../../tools/cli)' `films()` gives omui's and hanim's, and omui's `design film` runs it as a program. Without them, a view or an animation is refused with the way out, and a data module is read with its workspace's kinds (refused outside one: give its JSON).

Its operations are a catalog ([`video.ops.xdef.ts`](video.ops.xdef.ts), listed in [`src/catalog`](src/catalog)); how an Agent uses them is [`video.ops.md`](src/catalog/video.ops.md). Its own package: the WebM codec and the data evaluator are a tool's dependencies, not the library's (RC3.3: moved here from omui's command line).

Tests (`tests/tool_test.cpp`): a TypeScript description rendered to Y4M and its WAV and to WebM, probed back with exact frame and sample counts; a still at a time; the timing of 29.97 fps; a misspelt key at its line; a request without its output refused before it runs; a view refused with the way out. A view's film through the composition is meng' test.
