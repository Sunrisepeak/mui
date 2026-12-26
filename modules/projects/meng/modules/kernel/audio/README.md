# meng.audio

Sound and music as data: voices mixed into buses with effects into a limited master, a block at a time with nothing allocated. Every sample is a function of what was played and when, so an offline render is the same bits on every platform. Detail: [audio](../../../docs/audio.md).

```cpp
import meng.audio;

auto sounds = meng::audio::read_sounds(json, "fight.sound.xdef.json");   // problems at pointer, line and column
meng::audio::Mixer mixer;                                                // 48 kHz, 48 voices
const auto punch = mixer.add((*sounds)[0]);
mixer.duck("music", {.key = "sfx", .depth = 0.5f});
mixer.play(punch, /*at sample*/ 4800, /*gain*/ 0.9f, /*pan*/ -0.4f);     // from any thread
mixer.render(block);                                                     // on the audio thread, or offline
```

| It offers | |
|---|---|
| Sounds and music | Data made by `sounds` and `music` of `"meng/audio"`: synthesis, recordings, patches, patterns, intensity |
| The mix | Sample-exact starts, buses, effects, ducking, routing, plugins (`Effect`, `Source`), loudness figures |
| Matter sounds (feature `matter`) | A world's events sounded from the materials' properties |
| Place (feature `space`) | Per-ear delay, Doppler, air, head shade and walls; `heard()` as numbers |
| Design (feature `design`) | A project's banks and music as the subject `sound` |
| Command `omui-music` | `check`, `render`, `stats`, `fmt`: JSON out and an exit code |

## Edges

Buses, effects and sources are set up before rendering on another thread starts. No HRTF, reflections or reverb by geometry. No codec beyond WAV; no Web output. Devices are [device](device), timeline automation [timeline](timeline).

`mcpp test -p meng.audio` pins a piece's bits and covers the mix, music, matter sounds and space.
