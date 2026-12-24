# One Dot

A word stands in black water and lacks its dot. Someone made of light has the only light there is, and gives it away. A short film of about a minute, made in code as a Meng Studio project: the figure, the grains of light, the sea and the letters are drawn by hanim and mrender; the sounds are synthesised by meng.audio; the music is Scott Buckley's *Wildflowers*.

```sh
mstudio check           # every shot, the sounds and the cut read; each problem at its place
mstudio render          # out/film.webm: 1920 × 804, 24 frames a second, with its sound
```

It is drawn on the graphics card where there is one, and on the CPU with `--device cpu` — many times slower, the same bytes on every machine.

| | |
|---|---|
| [src/film.ts](src/film.ts) | The film: the shots in order, each sound at its moment, the parts of the music laid under them |
| [src/teaser.ts](src/teaser.ts) | The film in fifteen seconds: `mstudio render teaser` |
| [src/making.ts](src/making.ts) | How it was finished: three agents at one canvas, their work played again from its record ([data/making/](data/making), cut by [making](data/making.timeline.xdef.ts) and [making-whole](data/making-whole.timeline.xdef.ts)): `mstudio render src/making.ts` |
| [src/shots/](src/shots) | A module a shot, each saying only what happens in it |
| [src/stage.ts](src/stage.ts) | What every shot shares: the word, the sea, the one who carries the light, a few words of camera language |
| [src/sounds.ts](src/sounds.ts) | The sounds, made of waves and grains, in the music's key |
| [assets/](assets) | The figure and the recording, each with its author and licence |
| [data/story.md](data/story.md) | The story, shot by shot |
| [boards/](boards) | Pictures of the stages it went through, oldest first; `workbench-*.webp` show the workbench at work, a person and an agent changing `walk` by a property and `home` by one stretch of its code, made from [a list of requests](boards/workbench.requests.xdef.ts) |

The film is a function of its time: the same code gives the same pictures and the same sound. A shot is one module, so changing one changes that shot alone; what is shared is in `stage.ts`.

Licences: the music CC BY 4.0, the figure CC0 (see [assets](assets)); the code Apache-2.0.
