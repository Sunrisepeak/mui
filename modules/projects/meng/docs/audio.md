# Audio

`meng.audio` is sound and music as data: voices are mixed into buses, each bus runs through its effects (and may route into another) into a limited master, and a block is rendered at a time with nothing allocated. Every sample is a function of what was played and when, so an offline render is the same bits on every platform and a test can pin it.

```cpp
import meng.audio;
auto sounds = meng::audio::read_sounds(json, "fight.sound.xdef.json");   // each problem at its pointer, line and column
meng::audio::Mixer mixer;                                                // 48 kHz, 48 voices
const auto punch = mixer.add((*sounds)[0]);
mixer.add_effect("sfx", meng::audio::echo(0.09f, 0.3f, 0.25f, mixer.rate()));
mixer.duck("music", {.key = "sfx", .depth = 0.5f});
mixer.play(punch, /*at sample*/ 4800, /*gain*/ 0.9f, /*pan*/ -0.4f);     // from any thread
mixer.render(block);                                                     // on the audio thread, or offline
```

## Sounds

Made in code by `sounds({ <name>: { layers: [...] } })` of `"meng/audio"`; the library reads `{"$format": "sound@1", "sound": ...}`. A layer is a sine, triangle, band-limited square or saw, seeded noise, or a recording; its pitch and filter cutoff glide; an envelope, soft clipping, gain and equal-power pan shape it. Sounds are numbered in name order.

## The mix

Voices start on their exact sample; past the most at once, the oldest gives way. Buses have a gain and effects (low, high and band pass, echo, reverb, chorus, or the program's own `Effect`), may be routed (`route`) and ducked under another (`duck`). `automate_gain` multiplies a bus's gain by a prepared signal on the sample clock. A `Source` adds its own voices on the mixer's clock. The master has a peak limiter. `play` may run on another thread than `render`; buses, effects and sources are set up before rendering starts. Offline: `render`, `wav`, `hash`, `levels` (peak, RMS, integrated loudness per ITU-R BS.1770, bands, correlation). The DSP is built without contraction or fast math and takes transcendentals from `mlibs.math`'s deterministic ones.

## Music

A piece is made in code by `music({...})`: patches (the engines `analog`, `fm`, `pluck`, `drum`, or one of the built-ins by name), instruments, buses, patterns (note text or drum lanes), sections with layers that play in an intensity range, and an arrangement of intro, loop and outro. `read_music` reports a wrong note at its token; `Sequencer::attach` plays it, `set_intensity` takes effect at the next bar, `finish` plays the outro. Ticks become samples by an exact fraction, so a bar starts on its sample however long the piece has looped. `render_music` renders offline with intensity cues and solos.

## What matter sounds like

With the feature `matter` (`meng.audio.matter`), a world's events have names and materials have `ring` and `damping` (a pack, [acoustics](../modules/kernel/audio/packs/acoustics.matter.xdef.ts)): a recipe gives each event a shape (`strike`, `crumble`, `sizzle`) and each material's sound of it is made from its numbers. A scene of events renders to the same bits; hearing one allocates nothing and reads the world without changing it. `Sounds::hear` takes single events, a step's events (one sound per event and material, louder the more there were) or its landings.

## Sound in a place (`meng.audio.space`)

`Space` is a source of the mixer: `walls(mesh)`, `listen(ear pose)`, `emit`, `move`. Each ear hears the sound as it left the emitter when it was as far from the ear as sound travels in the time between, which gives arrival delay, exact Doppler and the ears' time difference from one rule; level falls with distance, air takes the highs, the head shades the far ear and each surface on the way lets `through` part. `heard()` reports name, cause, distance, direction, delay, pitch, surfaces and level at each ear: what an agent hears is what a person hears, as numbers. No HRTF, reflections, reverb by geometry or diffraction.

## A project's sound as a design

The feature `design` makes the subject `sound` over banks and music written in code: each scalar is a property written where the code writes it, and `sound.render` reports integrated loudness and true peak and can write a WAV. Catalog: [sound.ops.xdef.ts](../modules/kernel/audio/sound.ops.xdef.ts).

## The command

```sh
xdef snapshot piece.ts --write                                  # piece.json, what the tool reads
mcpp run --release omui-music -- check piece.json               # problems, or bars and seconds
mcpp run --release omui-music -- render piece.json --out piece.wav --seconds 60 --intensity 0.3@0,0.9@30
mcpp run --release omui-music -- stats piece.json --seconds 60  # loudness, bands, the limiter
mcpp run --release omui-music -- fmt piece.json
```

## Packages

| Package | |
|---|---|
| [audio.device](../modules/kernel/audio/device) | The system's output through miniaudio, or a null backend; a `Feed` for a renderer on the owner's thread |
| [audio.timeline](../modules/kernel/audio/timeline) | A bus's gain automated by a timeline clip, on the mixer's sample clock ([contract](../modules/kernel/audio/timeline/CONTRACT.md)) |

Trace category `audio`: spans `audio.render` and `audio.music`, counters for voices. Tests: `tests/audio_test.cpp` (sounds and the mixer), `tests/music_test.cpp` (pieces), `tests/space_test.cpp`, `tests/matter_test.cpp`. Not here: codecs beyond WAV, output on the Web.
