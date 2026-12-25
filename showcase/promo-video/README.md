# showcase.promo_video

openmui's film, *This pixel knows what it is*: sixty seconds and a fifteen-second cut (16:9 and 9:16), every shot a live openmui scene, the film itself data that checks its own acceptance.

![A beat of every chapter: the pixel, the wordmark, the counter in TypeScript and C++, the wall, the styles, the agent, the rewind, the command (drawn headless)](media/film.webp)

```sh
P="mcpp run --release -p showcase.promo_video --"
$P render promo --out promo.webm       # VP9 and Opus, 1080p60
$P still promo --at 6.5 --out mark.png # one frame
$P check promo                         # the acceptance, as JSON
```

- The cuts, the lines, the score and the look are declared data and modules, read from `--dir` when edited.
- A frame is a function of time: drawn directly or played to, the same pixels; `render` draws frames on any worker.
- `--cache DIR` draws again only the chunks an edit changed.

It does not render on the GPU, and it has no preview with hot reload. Commands, chapters, data, determinism and acceptance are in [docs/film.md](../docs/film.md); how it was made is in [dev-story.md](dev-story.md).

`mcpp test -p showcase.promo_video` reads both cuts, checks their data, pins sound and frames, and holds frames drawn directly to the frames played.
