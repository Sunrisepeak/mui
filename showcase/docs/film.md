# openmui's film

Sixty seconds at 60 frames a second, and a fifteen-second cut in 16:9 and 9:16, made with openmui: every shot is a live scene drawn on the headless host, the film is data, and it is checked against its own acceptance. How it was made is in [the dev story](../promo-video/dev-story.md).

## Commands

```sh
P="mcpp run --release -p showcase.promo_video --"
$P render promo --out promo.webm                       # VP9 and Opus, 1080p60
$P render promo --out promo.webm --scale 2             # 4K60
$P render short --out short-916.webm --size 1080x1920  # the 15 s cut, 9:16
$P render promo --out promo.frames.txt                 # every frame's pixel hash, no encoding
$P still promo --at 6.5 --out wordmark.png             # one frame
$P sound promo --out promo.wav                         # the sound track
$P check promo                                         # the acceptance, as JSON
$P choreography promo                                  # every shot's timing
$P render promo --dir showcase/promo-video --out x.webm  # an edited copy of the data
$P render promo --out promo.webm --cache .omui-cache --realtime --speed 8  # only what an edit changed
```

`--workers N` draws N frames at once (default a quarter of the cores, at most 8). `--realtime --speed 7 --bitrate 10000` trades the same bytes everywhere for a faster encode.

## Chapters

| Time | Chapter | What it shows |
|---|---|---|
| 0:00 | Hook | a pixel lights, and its label is read from the object ids and the semantic tree |
| 0:04 | Title | the camera pulls back through a panel's real pixels while its semantic tree grows |
| 0:08 | Code | the tally counter in TypeScript and C++, each run in its own runtime, trees and pixel hashes side by side |
| 0:16 | Infinite | from a live page out to a wall of a thousand documents |
| 0:28 | Styles | five styles on the beat, the semantic tree hashed each frame and unchanged |
| 0:36 | Agent | an agent acts; a destructive request stops with `needs-answer` |
| 0:46 | Time | the film rewinds itself; a game plays the same frames again |
| 0:55 | End | back into the pixel, a cursor: `omui new hello` |

## The data

Every file is carried in the program (`omui.build.embed`) and read from `--dir` when edited.

- `promo.timeline.xdef.ts`, `short.timeline.xdef.ts`: the cuts (`hanim.timeline`): picture clips whose keyed properties are cameras and choreography, the lines' track, music, cues and markers.
- `promo.subtitles.xdef.ts`: every line in Chinese and English.
- `music/promo.ts`, `sounds/promo.ts`: the score (`meng.audio`, 120 beats a minute) and the sounds.
- `blueprint.style.xdef.ts`, `script/*.md`, `code/tally.*`: the look, the storyboard, the two versions of the counter.

## How it works

- **A frame is a function of time.** A shot is mounted at time 0 and sets what its time says before each frame; what changes in a step happens at a *moment* on a frame. A frame drawn directly is the frame playing up to it gives, so `render` draws any frames on any worker.
- **Frames are drawn complete** (`HeadlessOptions::complete_frames`): a canvas makes every texture the frame shows before drawing.
- **The overlay** is a view of its own on the cut's time: lines in the title-safe area, chapter, timeline and playhead, and the tape's look over a `film` clip.
- **The rewind is data:** a `film` clip plays the cut's own frames at −5×, with its sound backwards.
- **The sound** is the score placed by its clips into `meng.audio`'s mixer with every cue on its frame's first sample, the music ducked, one limiter.

## Rendering after an edit

`--cache DIR` keys each frame by what it depends on: the program's bytes and options, the files the shots read, the clip's definition and place, the lines up and the overlay. Two-second chunks, each begun with a key frame and encoded alone, are kept by their frames' digests (`meng.video.webm`'s `encode_webm_chunked`); unchanged chunks are copied. The file is the same bytes whichever chunks were found.

## Acceptance

`check` and `tests/promo_test.cpp` measure these.

| Item | Standard | Measured |
|---|---|---|
| Duration | 60 ± 5 s; short 15 ± 1 s | 60.000 s (3600 frames); 15.000 s (900) |
| Format | 1080p60 and 4K60; 16:9 and 9:16 | 1920 × 1080, 3840 × 2160 at scale 2, 1080 × 1920 |
| Determinism | the same bytes twice on the CPU | all 3600 frame hashes the same with 1, 8 and 16 workers, and between debug and release |
| Seek | a frame drawn directly is the frame played to | 24 frames across every chapter, after moments and through the rewind |
| Typography | no overlap, inside the safe area, no blank frame | no problem in the sampled frames of all three cuts |
| Reading time | each line up long enough | at least 1 s; at most 9 Chinese or 17 English characters a second |
| Beats | cuts and hits within a frame | 0.00 frames off; onsets within 0.36 |
| Rendering 60 s of 1080p60 | 60 s or less on the CPU | frames alone 36 s (8 workers) or 85 s (one) on a shared 32-core machine |
| Rendering after an edit | one shot changed, 3 s or less | 3 of 30 chunks drawn again, 10 s; nothing changed, 2 s |

Not done: rendering and encoding on the GPU, the second cache layer (static subtrees), a preview with hot reload, and the comparison with outside benchmarks.

## Tests

`tests/promo_test.cpp` reads both cuts and finds mistakes planted in them; checks the data, pins sound and frames (one per chapter, one at 1080p, one at 4K), frames drawn directly against played, the rewind, typography, and the frame digests.

## A film of one's own

Copy the package and replace the clips and keys, the lines and the score; write a `Shot` for each scene: a view, what its time says, its moments and cues. Its timing is a `Choreography` of named tween spans on one `hanim::Timeline`, listed by `choreography`; `check` holds it to the same acceptance.
