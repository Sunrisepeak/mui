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

The command is the subject `video` behind the tool kernel's entries (meng.agent:host): records on standard output, a line each, the data first and the result last; exit 0 done, 1 failed (why, and the ways out), 2 arguments that make no request. `video mcp` offers the same operations to an MCP client. A film is what a module exports (`film({…})` of `"meng/video"`: its default, or the one named after `#`; read by `mlibs::xdef::content`) or a description's JSON: the sync card, PNG files, or a source by its name — a view, an animation, what a program adds —, alone or several cut together, with the sound track [meng.video](..) renders offline.

Films are meng.video's; the frames of an omui view are omui's (a view drawn on the headless host's clock). This package does not know omui (the layers go one way): every source beside the card and PNG files is a `Source` registered by its name in `Sources::kinds` — how long and how large it is, its frames from a first one on, what draws them —, and what a film's modules import by name in `Sources::modules`. [meng](../../../../apps/meng)' `video_sources()` registers omui's `view` and hanim's `animation`; a program adds its own to them and makes its subject (`Video`), and omui's `design film` runs `meng`'s as a program. A kind no source draws is refused at its place in the film, naming those there are and the nearest word, by `check` as well, before anything is drawn.

A shot, and `from`, may carry `with`, an object its source alone reads: meng.video keeps it as written and hands it on with the description. A source refuses what it does not read at its place (`unread` says so for it: `/video/from/cut/1/with/theem`, the nearest word it reads). `view` and `animation` read nothing yet.

Its operations are a catalog ([`video.ops.xdef.ts`](video.ops.xdef.ts), listed in [`src/catalog`](src/catalog)); how an Agent uses them is [`video.ops.md`](src/catalog/video.ops.md). Its own package: the WebM codec and the data evaluator are a tool's dependencies, not the library's (RC3.3: moved here from omui's command line).

A project's films made in code are also a design, the subject `film` (`meng.video.tool.design`; D-425): each film a module exports, its shots in order, its music, its laid pieces, cues and effects; each value written where the code writes it (`film.set`, `.insert`, `.remove`, `.move`, `.edit`), the timeline's rows and the requests that move a cue or time a shot, and `preview` the film's picture at a moment: a shot that is one of the project's own animations is drawn by who holds them, at its own time and the film's size (`Films::borrows`; through a dissolve the two mixed as light), so a change of a shot shows as soon as in its document; the card, PNG files, a `with` and another program's sources are the film's own to draw, a frame at the size asked. One who cannot listen hears it by `film.listen`: the whole or a stretch mixed as `render` mixes it, its integrated loudness, true peak and a level a second (the loudest momentary loudness wholly in it), and a WAV below the project where asked. Operations: [`film.ops.xdef.ts`](film.ops.xdef.ts); case: [tests/film_design_test.cpp](tests/film_design_test.cpp).

Tests (`tests/tool_test.cpp`): a TypeScript description rendered to Y4M and its WAV and to WebM, probed back with exact frame and sample counts; a still at a time; the timing of 29.97 fps; a misspelt key at its line; a request without its output refused before it runs; a view refused with the way out; a kind none draws, a `with` misspelt and a shot without a length refused at their places. A view's film, and a program's source cut between two animations, through the composition are meng' test.
