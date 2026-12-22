# mstudio.example.one_dot

The film [One dot](../../../hanim/apps/hanim/films/README.md) with its sound: the pictures are hanim's, the score and the sounds are meng.audio's, the film is meng.video's — each a text file, put together by one command.

| File | |
|---|---|
| [one-dot.video.xdef.ts](one-dot.video.xdef.ts) | The film: 1,737 frames at 60 a second, the score, and a cue on the frame of each thing that strikes |
| [one-dot.music.xdef.ts](one-dot.music.xdef.ts) | The score: twelve bars at 100 beats a minute, no drums; the harmony follows the film's parts |
| [one-dot.sound.xdef.ts](one-dot.sound.xdef.ts) | The sounds: the dot landing, a letter, a thing crossing, time running back |

```sh
hanim document.render --file ../../../hanim/apps/hanim/films/one-dot.animation.xdef.json --out frames/f --at "[0,0.016667,…]"
meng video render one-dot.video.xdef.ts --out one-dot.webm
```

Agent surface: the film is the subjects `document` (hanim), `music`, `sound` and `video` (meng), each checked, read and changed by its own operations; nothing here is a picture or a recording to edit by hand.
